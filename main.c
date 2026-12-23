/**
 ******************************************************************************
 * 文件：main.c                    智能锁 —— 单文件"看得懂版"
 * ----------------------------------------------------------------------------
 *  【为什么这个文件叫 main.c，而且里面什么都写】
 *  以前拆成 8 个文件、十几个函数互相调用，跳来跳去看不出主线；
 *  现在锁要想的所有事都在这一文件里，从上往下读，就是完整故事。
 *  （编译器/STVD 只认"哪个文件里有 main() 函数"，文件名其实随意，
 *    叫 main.c 只是照顾大家看工程的习惯。）
 *
 *  【整套东西就 5 句人话】
 *   1. 上电 → 把芯片跑起来（时钟、1ms 计时、串口、电机、蜂鸣器、触摸芯片）
 *   2. 一直做一件事：等有人按键。没人按就去睡觉（最省电）。
 *   3. 有人按了数字键 → 请他输满 6 位 → 按 Y 确认
 *        密码对 = 用户密码 → 开锁
 *        密码对 = 管理员密码 → 进管理员菜单（加指纹 / 删指纹 / 清空 / 改密码）
 *   4. 有人摸了指纹头 → 让指纹模块比对 → 对上就开锁
 *   5. 开锁 = 电机正转 0.8 秒；5 秒后自动反转 0.8 秒上锁
 *
 *  【这个文件的阅读顺序（也是它的书写顺序）】
 *   第 1 段  几个数字（时间、密码位数）
 *   第 2 段  几个变量（人在输什么）
 *   第 3 段  小工具：现在按着哪个键 / 等一个键
 *   第 4 段  小工具：跟指纹模块说话的固定套路
 *   第 5 段  动作：开锁 / 加指纹 / 删指纹 / 清空 / 改密码
 *   第 6 段  动作：输入密码、管理员菜单
 *   第 7 段  main：初始化 + 永远循环
 *
 *  【重要说明】
 *   - 函数名用英文（Cosmic 编译器不认中文变量名），但注释全用中文讲人话。
 *   - 这里的写法叫"顺序式/阻塞式"：一个函数进去就一直等结果，等到才出来。
 *     好处是像讲故事一样好懂；代价是等待期间芯片不干别的。
 *     对智能锁来说没关系（开门那几秒确实没有别的事要做）。
 *   - 想加新功能，基本只在第 5、6 段里加"动作"函数，main 几乎不用动。
 ******************************************************************************
 */

#include "My_Beep.h"	/* 响一声 / 成功两声 / 错误长两声 */
#include "My_Finger.h"	/* 指纹模块：上电断电、串口缓冲、帧解析、现成命令 */
#include "My_I2C_TCH.h" /* 读触摸按键芯片 */
#include "My_Motor.h"	/* 电机：正转开锁、反转上锁 */
#include "My_Other.h"	/* 初始化、delay()、1ms 计时、休眠唤醒 */
#include "My_Usart.h"	/* 往串口发一串字节 */
#include "password.h"	/* 密码：存在 EEPROM 里的校验和修改 */
#include "stm8l15x.h"

/* ==========================================================================
 * 第 1 段：几个数字（想改手感就改这里）
 * ========================================================================== */

#define PWD_LEN 6		   /* 密码几位 */
#define KEY_IDLE_MS 3000   /* 待机时等多久没人按就睡觉 */
#define PWD_INPUT_MS 10000 /* 输密码最多磨蹭多久 */
#define MENU_IDLE_MS 15000 /* 管理员菜单多久不动自动退出 */
#define MOTOR_MS 800	   /* 电机转多久（开锁/上锁各一次） */
#define DOOR_OPEN_MS 5000  /* 门开多久后自动上锁 */
#define FP_WAIT_MS 5000	   /* 等指纹模块回话最多多久 */

/* ==========================================================================
 * 第 2 段：变量
 * --------------------------------------------------------------------------
 * 这个"看得懂版"故意只留两个全局变量，其余都用函数里的局部变量，
 * 免得你又要在文件之间找"这个变量是谁改的"。
 * ========================================================================== */

/* 指纹头被人摸过（中断里置 1，见 stm8l15x_it.c） */
extern volatile uint8_t g_finger_wake;

/* ==========================================================================
 * 第 3 段：小工具 —— 怎么知道"现在按了哪个键"
 * --------------------------------------------------------------------------
 * 触摸芯片会告诉我们"第几条通道被按了"（1~12）。
 * 你的板子上这 12 条通道对应什么，是硬件决定的，所以要先翻译成"键名字"：
 *
 *      通道 1  = X（功能键：退格 / 返回）
 *      通道 2  = 7     通道 3  = 4     通道 4  = 1     通道 5  = 2
 *      通道 6  = 0     通道 7  = 8     通道 8  = 5     通道 9  = 3
 *      通道 10 = 6     通道 11 = 9     通道 12 = Y（确认键）
 * ========================================================================== */

/**
 * @brief 现在手指按在哪个键上？（这是"照一张相"，不含等待）
 * @return '0'~'9' 或 'X' 或 'Y'；没人按返回 -1
 */
static int Key_Now(void) {
	/* 下标 = 通道号，值 = 键名字；0 表示这条通道没有键 */
	static const char map[13] = {
		0,	 /* 0 ：不存在 */
		'X', /* 1 ：功能键 */
		'7', /* 2 */
		'4', /* 3 */
		'1', /* 4 */
		'2', /* 5 */
		'0', /* 6 */
		'8', /* 7 */
		'5', /* 8 */
		'3', /* 9 */
		'6', /* 10 */
		'9', /* 11 */
		'Y'	 /* 12：确认键 */
	};
	uint8_t raw[12]; /* 芯片一次给 12 个通道的状态（每 2 位一个通道） */
	uint8_t ch;

	TSM12_ReadAllKeys(raw);		  /* 读一次芯片 */
	ch = TSM12_GetSingleKey(raw); /* 只认"唯一被按下的那个"：0=没按，0xFF=好几个一起按 */

	if (ch == 0 || ch > 12) { return -1; /* 没按 / 多键同按，都算"没有有效按键" */ }
	if (map[ch] == 0) { return -1; }
	return map[ch];
}

/**
 * @brief 等一个键：等到有人按下并且松手，才算一次；等不到就返回 -1
 *
 * 【为什么要"读两次一样的才算数"】
 *   手指刚碰上去时，芯片可能一会儿报"按了"一会儿报"没按"（抖动）。
 *   就像电梯按钮，碰一下就松不算按了两次。
 *   所以：读到键 → 等 20ms → 再读一次 → 两次一样才承认。
 *
 * 【为什么"等松手再返回"】
 *   如果不等松手，人按住 1 秒，程序就会认为他按了十几次（密码变 111111）。
 */
static int Wait_Key(uint16_t ms) {
	uint16_t t0 = get_systick(); /* 记住开始时间（毫秒计数） */
	int first, second;
	uint16_t t1;

	while ((uint16_t)(get_systick() - t0) < ms) { /* 还没超时 */
		first = Key_Now();
		if (first < 0) { continue; /* 没人按，继续等 */ }

		delay(20); /* 等 20 毫秒再看一眼（消抖） */
		second = Key_Now();
		if (second != first) { continue; /* 两次不一样，说明是抖动，不认 */ }

		v_Beep_Short(); /* "滴"一声：告诉用户"我收到了" */

		/* 等他松手（最多等 3 秒，防止手指一直压着导致卡死） */
		t1 = get_systick();
		while (Key_Now() == first) {
			if ((uint16_t)(get_systick() - t1) > 3000) { break; }
		}
		return first; /* 返回键名字 */
	}
	return -1; /* 超时，没人按 */
}

/**
 * @brief 睡觉：CPU 停住，直到有人摸按键或摸指纹头
 *
 * 这是省电的关键：halt 之后电流从毫安级掉到微安级，干电池才能撑很久。
 * 指纹模块也一起断电（它自己很耗电）。
 */
static void Sleep_Wait(void) {
	uint16_t t0;

	Finger_PowerOff();		/* 指纹模块断电 */
	System_EnterHalt();		/* ★ CPU 停在这一行，直到 PD1/PD2 来了上升沿 */
	System_WakeupRestore(); /* 醒来后把时钟、串口、1ms 计时重新打开 */

	g_touch_wake_flag = 0; /* 清掉"是被按键叫醒的"这个标记 */

	/* 叫醒我们的那只手可能还按在按键上，等它抬起来再继续，
	   否则一醒来就当成"用户按了一下"，密码会莫名多一位 */
	t0 = get_systick();
	while (Key_Now() >= 0) {
		if ((uint16_t)(get_systick() - t0) > 2000) { break; }
	}
}

/* ==========================================================================
 * 第 4 段：小工具 —— 跟指纹模块说话
 * --------------------------------------------------------------------------
 * 指纹模块像个"只会做指定动作的工人"：你递一张纸条（一串字节），
 * 他做完回一张纸条（一串字节），纸条上有"成功码"。
 *
 * 递纸条的固定套路永远是这三步：
 *   ① 先把收信箱倒空（不然会看到上一条的旧回话）
 *   ② 把命令发出去
 *   ③ 等着收他的回话，最多等几秒
 *
 * 回话里的"成功码"：0x00 = 做成了；0x02 = 没手指；0x09 = 不认识的指纹……
 * ========================================================================== */

/**
 * @brief 递一张纸条，等回话
 * @param cmd     要发的那串字节
 * @param len     多少个字节
 * @param wait_ms 最多等多久
 * @return 0 = 成功；1~255 = 模块报的错误码；-1 = 等超时了
 */
static int Fp_Do(const uint8_t *cmd, uint16_t len, uint16_t wait_ms) {
	uint16_t t0;
	int16_t code;

	vFinger_Parse_Reset(); /* 收信箱的"看信进度"复位 */
	vFinger_Clear_Rx();	   /* 收信箱倒空 */
	USARTx_SendString(USART3, (uint8_t *)cmd, len);

	t0 = get_systick();
	while ((uint16_t)(get_systick() - t0) < wait_ms) {
		code = uFinger_Poll_Frame(); /* 看看回话凑齐一整个纸条没有 */
		if (code >= 0) { return (int)code; /* 收到了，把成功码/错误码交出去 */ }
	}
	return -1; /* 模块没理我 */
}

/**
 * @brief 现场拼一张"命令纸条"
 *
 * 模块要求的纸条格式（对照手册第 3 节）：
 *   EF 01 | FF FF FF FF | 01 | 长度H 长度L | 指令码 | 参数… | 校验H 校验L
 *   包头      收件人(广播)  命令   后面多少字节    干什么   细节    防错码
 *
 * 为什么"存到几号"这种命令不能提前写成常量？因为编号是你现场输的，
 * 校验和会跟着变，只能现场算。
 *
 * @param out   拼好的纸条放这（给 20 字节够用）
 * @param cmd   指令码：0x02 生成特征 / 0x05 合并 / 0x06 存模板 / 0x0C 删模板
 * @param param 参数（可以没有）
 * @param n     参数几个
 * @return 纸条一共多少字节
 */
static uint16_t Fp_Make(uint8_t *out, uint8_t cmd, const uint8_t *param, uint8_t n) {
	uint16_t sum = 0;
	uint16_t len;
	uint8_t i = 0;
	uint8_t k;

	out[i++] = 0xEF; /* 包头 */
	out[i++] = 0x01;
	out[i++] = 0xFF; /* 收件人 = 广播（谁收到谁执行） */
	out[i++] = 0xFF;
	out[i++] = 0xFF;
	out[i++] = 0xFF;
	out[i++] = 0x01; /* 这是"命令"，不是"回话" */

	len = (uint16_t)(n + 2); // 参数 n + 校验 2 */
	out[i++] = (uint8_t)(len >> 8);
	out[i++] = (uint8_t)(len & 0xFF);

	out[i++] = cmd;			  /* 指令码 */
	for (k = 0; k < n; k++) { /* 参数 */
		out[i++] = param[k];
	}

	for (k = 6; k < i; k++) { /* 校验和：从头一直加到最后一个参数 */
		sum += out[k];
	}
	out[i++] = (uint8_t)(sum >> 8);
	out[i++] = (uint8_t)(sum & 0xFF);

	return i;
}

/**
 * @brief 指纹模块上电 + 打个招呼，准备好干活
 * @return 0 = 准备好了
 */
static int Fp_Ready(void) {
	Finger_PowerOn();					/* 上电（里面自带 100ms 等待） */
	Fp_Do(Cmd_Try_0, CMD_LEN_TRY, 300); /* 握手：回什么都无所谓，通个电就行 */
	vFinger_Clear_Rx();					/* 上电瞬间模块会吐乱码，倒掉 */
	return 0;
}

/**
 * @brief 采一张指纹图（手没放好会自动重试 3 次）
 * @return 0 = 采到了
 */
static int Fp_Photo(void) {
	int r = -1;
	uint8_t i;

	for (i = 0; i < 3; i++) {
		r = Fp_Do(Cmd_Photo_1, CMD_LEN_PHOTO, FP_WAIT_MS);
		if (r == 0) { return 0; }
		if (r == 0x02 || r == 0x03 || r == 0x07) {
			/* 0x02 手指没放上 / 0x03 图像太差 / 0x07 特征点太少 → 再给他一次机会 */
			delay(200);
			continue;
		}
		return r; /* 其它错误直接报上去 */
	}
	return r;
}

/* ==========================================================================
 * 第 5 段：动作 —— 每一个"锁会做的事"都是一个函数
 * --------------------------------------------------------------------------
 * 下面先"打个招呼"（函数声明）：因为 Add_Finger 里要用 Ask_Number，
 * 而 Ask_Number 写得更靠后。C 语言要求"用之前先说过有这个东西"。
 * ========================================================================== */

static int Ask_Number(void); /* 让人输两位数字（选指纹编号） */
static void Open_Lock(void); /* 开锁（电机正转 → 等 → 反转上锁） */

/**
 * @brief 开锁：响两声 → 电机正转 0.8 秒 → 门开 5 秒 → 电机反转 0.8 秒
 */
static void Open_Lock(void) {
	v_Beep_Success();	 /* 滴滴：告诉用户"验证通过" */
	v_Motor_Unlock();	 /* 正转 0.8 秒（这个函数里自带延时和停止） */
	delay(DOOR_OPEN_MS); /* 门开着，让人推门进去（这 5 秒芯片只顾着数时间） */
	v_Motor_lock();		 /* 反转 0.8 秒，把锁舌顶回去 */
}

/**
 * @brief 指纹比对 + 对上就开锁
 */
static void Verify_Finger(void) {
	uint8_t param[2];
	uint8_t frame[20];
	uint16_t len;
	int r;

	if (Fp_Ready() != 0) {
		Finger_PowerOff();
		v_Beep_Error();
		return;
	}

	v_Beep_Short(); /* 滴：提示"手指按上去" */

	r = Fp_Photo(); /* ① 拍一张 */
	if (r == 0) {
		param[0] = 0x01; /* ② 把图变成"特征"存到 1 号缓冲区 */
		param[1] = 0x00;
		len = Fp_Make(frame, 0x02, param, 2);
		r = Fp_Do(frame, len, FP_WAIT_MS);
	}
	if (r == 0) { r = Fp_Do(Cmd_Feature_Check, CMD_LEN_CHECK, FP_WAIT_MS); /* ③ 在库里搜一遍 */ }

	Finger_PowerOff(); /* 干完活立刻断电，省电 */

	if (r == 0) {
		Open_Lock(); /* 搜到了（0x00）→ 开锁 */
	} else {
		v_Beep_Error(); /* 0x09 = 陌生指纹 / -1 = 模块没反应 */
	}
}

/**
 * @brief 加一个指纹（管理员菜单里按 1）
 *
 * 为什么手要按两次？
 *   跟录人脸让你"转一下头"一个意思：两个角度的图合成一个模板，以后更好认。
 */
static void Add_Finger(void) {
	uint8_t param[3];
	uint8_t frame[20];
	uint16_t len;
	int id;
	int r;

	/* ① 先问要存到几号（0~99） */
	id = Ask_Number();
	if (id < 0) { return; }

	if (Fp_Ready() != 0) {
		Finger_PowerOff();
		v_Beep_Error();
		return;
	}

	/* ② 第一次按手指 */
	v_Beep_Short(); /* 滴一声：请按第一次 */
	r = Fp_Photo();
	if (r == 0) {
		param[0] = 0x01; /* 生成特征，存 1 号缓冲区 */
		param[1] = 0x00;
		len = Fp_Make(frame, 0x02, param, 2);
		r = Fp_Do(frame, len, FP_WAIT_MS);
	}

	/* ③ 第二次按手指 */
	if (r == 0) {
		v_Beep_Success(); /* 滴滴两声：再按一次 */
		r = Fp_Photo();
	}
	if (r == 0) {
		param[0] = 0x02; /* 生成特征，存 2 号缓冲区 */
		param[1] = 0x00;
		len = Fp_Make(frame, 0x02, param, 2);
		r = Fp_Do(frame, len, FP_WAIT_MS);
	}

	/* ④ 把两个特征合成一个模板 */
	if (r == 0) {
		len = Fp_Make(frame, 0x05, param, 0); /* 合并，没有参数 */
		r = Fp_Do(frame, len, FP_WAIT_MS);
	}

	/* ⑤ 把模板存到 id 号 */
	if (r == 0) {
		param[0] = 0x01;		/* 用 1 号缓冲区的内容 */
		param[1] = 0x00;		/* 编号高字节 */
		param[2] = (uint8_t)id; /* 编号低字节 */
		len = Fp_Make(frame, 0x06, param, 3);
		r = Fp_Do(frame, len, FP_WAIT_MS);
	}

	Finger_PowerOff();

	if (r == 0) {
		v_Beep_Success(); /* 滴滴：录好了 */
	} else {
		v_Beep_Error(); /* 中途失败，请重来 */
	}
}

/**
 * @brief 删掉一个指纹（管理员菜单里按 2）
 */
static void Del_Finger(void) {
	uint8_t param[4];
	uint8_t frame[20];
	uint16_t len;
	int id;
	int r;

	id = Ask_Number();
	if (id < 0) { return; }

	Fp_Ready();
	param[0] = 0x00; /* 从 id 号开始删 */
	param[1] = (uint8_t)id;
	param[2] = 0x00; /* 删 1 个 */
	param[3] = 0x01;
	len = Fp_Make(frame, 0x0C, param, 4);
	r = Fp_Do(frame, len, FP_WAIT_MS);
	Finger_PowerOff();

	if (r == 0) {
		v_Beep_Success();
	} else {
		v_Beep_Error();
	}
}

/**
 * @brief 清空全部指纹（管理员菜单里按 3）—— 危险操作，要再按 Y 确认
 */
static void Clear_All_Finger(void) {
	int k;
	int r;

	v_Beep_Success();	 /* 滴滴两声：注意，这是危险操作 */
	k = Wait_Key(10000); /* 等你按 Y 确认 */
	if (k != 'Y') { return; /* 没确认，什么都不做 */ }

	Fp_Ready();
	r = Fp_Do(Cmd_Delate_ALL, CMD_LEN_DELALL, FP_WAIT_MS * 3); /* 清空比较慢，多等一会 */
	Finger_PowerOff();

	if (r == 0) {
		v_Beep_Success();
	} else {
		v_Beep_Error();
	}
}

/**
 * @brief 改用户密码（管理员菜单里按 4）
 */
static void Change_Pwd(void) {
	uint8_t pwd[PWD_LEN];
	uint8_t n = 0;
	int k;

	/* 收 6 个数字 */
	while (n < PWD_LEN) {
		k = Wait_Key(PWD_INPUT_MS);
		if (k < 0) {
			v_Beep_Error(); /* 半天不按，作废 */
			return;
		}
		if (k == 'X') { /* X = 退格 */
			if (n > 0) { n--; }
			continue;
		}
		if (k == 'Y') { /* 没输满就按 Y，也作废 */
			v_Beep_Error();
			return;
		}
		pwd[n] = (uint8_t)k;
		n++;
	}

	/* 再按一次 Y 才算确认（防止手滑） */
	k = Wait_Key(PWD_INPUT_MS);
	if (k != 'Y') {
		v_Beep_Error();
		return;
	}

	Pwd_Save_User(pwd); /* 写进 EEPROM，断电不丢 */
	v_Beep_Success();
}

/**
 * @brief 让人输两位数字（0~99），用来选指纹编号
 * @return 0~99；按 X 或超时返回 -1
 */
static int Ask_Number(void) {
	int a, b;

	a = Wait_Key(MENU_IDLE_MS);
	if (a < '0' || a > '9') {
		v_Beep_Error();
		return -1;
	}
	b = Wait_Key(MENU_IDLE_MS);
	if (b < '0' || b > '9') {
		v_Beep_Error();
		return -1;
	}
	return (a - '0') * 10 + (b - '0');
}

/**
 * @brief 管理员菜单：1 加  2 删  3 清空  4 改密码  X/0 退出
 *
 * 一直待在这里，直到你按 X 或 0，或者 15 秒不按键。
 */
static void Admin_Menu(void) {
	int k;

	while (1) {
		k = Wait_Key(MENU_IDLE_MS);
		if (k < 0 || k == 'X' || k == '0') { return; /* 退出菜单 */ }

		if (k == '1') {
			Add_Finger();
		} else if (k == '2') {
			Del_Finger();
		} else if (k == '3') {
			Clear_All_Finger();
		} else if (k == '4') {
			Change_Pwd();
		} else {
			v_Beep_Error(); /* 菜单里没有这个选项 */
		}
	}
}

/**
 * @brief 输密码：进来时已经按了第一个数字，这里接着收后面的
 *
 * 规则：
 *   数字键 = 输一位
 *   X      = 退格（退光了就回待机）
 *   Y      = 提交
 * 提交后判断：是用户密码 → 开锁；是管理员密码 → 进菜单；都不是 → 报错。
 */
static void Input_Pwd(int first_digit) {
	uint8_t pwd[PWD_LEN];
	uint8_t n = 0;
	uint16_t t0 = get_systick();
	int k;

	pwd[n] = (uint8_t)first_digit;
	n = 1;

	while (1) {
		/* 磨磨蹭蹭超过 10 秒就作废（防止别人乱按试探） */
		if ((uint16_t)(get_systick() - t0) > PWD_INPUT_MS) {
			v_Beep_Error();
			return;
		}

		k = Wait_Key(1000);
		if (k < 0) { continue; /* 这 1 秒没按，回去看有没有超时 */ }

		if (k == 'X') { /* 退格 */
			if (n > 0) { n--; }
			if (n == 0) { return; /* 全退光了，回待机 */ }
			continue;
		}

		if (k == 'Y') { /* 提交 */
			break;
		}

		if (n < PWD_LEN) {
			pwd[n] = (uint8_t)k;
			n++;
		}

		if (n >= PWD_LEN) {
			/* 输满 6 位不用再等，直接当提交（也可以改成"必须按 Y"） */
			break;
		}
	}

	if (n != PWD_LEN) {
		v_Beep_Error(); /* 位数不够，不算 */
		return;
	}

	/* 判断这 6 位是谁的密码 */
	if (Pwd_Check_User(pwd, PWD_LEN)) {
		Open_Lock(); /* 用户密码 → 开锁 */
	} else if (Pwd_Check_Admin(pwd, PWD_LEN)) {
		v_Beep_Success(); /* 管理员密码 → 进菜单 */
		Admin_Menu();
	} else {
		v_Beep_Error(); /* 都不对 */
	}
}

/* ==========================================================================
 * 第 6 段：main —— 全部故事从这里开始
 * ========================================================================== */

int main(void) {
	int k;

	/* ---------- ① 把硬件跑起来（细节都在别的文件里，这里只管"叫一声"） ---------- */
	v_All_Init();	  /* 16MHz 时钟、1ms 计时、串口、触摸芯片、电机、蜂鸣器 */
	Pwd_Load();		  /* 从 EEPROM 读密码；第一次上电会自动写默认密码 */
	v_Beep_Success(); /* 滴滴两声：我起来了 */
	/* ---------- ② 永远循环：等按键 → 做事 ---------- */
	while (1) {
		k = Wait_Key(KEY_IDLE_MS); /* 最多等 3 秒 */

		if (k < 0) {
			/* 3 秒没人按键。先看看是不是有人摸了指纹头把我们叫醒的 */
			if (g_finger_wake) {
				g_finger_wake = 0;
				Verify_Finger(); /* 指纹开锁 */
			} else {
				Sleep_Wait(); /* 真没人，睡觉去 */
			}
			continue;
		}

		/* 有按键：只处理数字键（其余键在待机状态没意义） */
		if (k >= '0' && k <= '9') { Input_Pwd(k); /* 这一位是密码的第一位，剩下的在函数里收 */ }
	}
}

/* ==========================================================================
 * 附：想改功能，照这个模板加
 * --------------------------------------------------------------------------
 * 例："长按 3 秒开锁"太复杂，简单点——"按 9 再按 9 进入设置"：
 *
 *   1) 在 main 的 if (k >= '0' && k <= '9') 里加特判；
 *   2) 在第 5 段加一个新函数 static void My_New_Thing(void) { ... }
 *   3) 里面照样用 Wait_Key() 收键、用 v_Beep_*() 给提示、用 Open_Lock() 开锁。
 * 不用碰任何其它文件。
 * ========================================================================== */
