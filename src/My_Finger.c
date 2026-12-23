/**
 ******************************************************************************
 * @file    My_Finger.c
 * @brief   指纹模块驱动层：命令表 + 环形缓冲 + 协议帧解析 + 电源控制
 *
 * ===================== 一帧数据长什么样 =====================
 *
 *   EF 01 | FF FF FF FF | 01 | 00 03 | 35 | 00 | 39
 *   ↑包头  ↑模块地址(4)  ↑包标识 ↑长度  ↑指令 ↑参数 ↑校验和(2字节)
 *
 *   包标识：0x01 = 主机发给模块的命令
 *           0x07 = 模块回给主机的应答
 *   长度  ：从"指令码"算到"校验和"，即 1 + 参数个数 + 2
 *   校验和：从"包标识"开始，逐字节累加（这就是为什么每个命令表的最后两个字节
 *           看起来像乱码，其实都是算出来的）
 *
 * ===================== 解析器怎么工作 =====================
 *   串口是一个字节一个字节来的，不可能一上来就是一整帧。
 *   所以解析器是个"状态机"，像检票口一样按顺序检查：
 *     等包头EF -> 等第二个包头01 -> 收4字节地址 -> 收包标识 -> 收长度H/L
 *     -> 收数据... -> 收校验和 -> 校验对不对 -> 这一帧成立
 *   任何一个环节对不上，就回到"等包头"，从头再来（防止被垃圾字节带偏）。
 ******************************************************************************
 */
#include "My_Finger.h"
#include "My_Beep.h"
#include "My_Other.h"
#include "My_Usart.h"
#include "stm8l15x.h"
#include <stddef.h>

/* ==========================================================================
 * 一、命令表（全部按上面格式算好了校验和，直接用）
 * ========================================================================== */

/* 采图：让模块拍一张指纹图（这一步只是"拍照"，不做比对） */
const uint8_t Cmd_Photo_1[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x01, 0x00, 0x05};

/* 生成特征到 1 号缓冲区（把刚才那张图变成"特征点"） */
const uint8_t Cmd_Feature_Build_2[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x02, 0x01, 0x00, 0x08};

/* 生成特征到 2 号缓冲区（录入时第二次按压用这个） */
const uint8_t Cmd_Feature_Build_2_2[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x02, 0x02, 0x00, 0x09};

/* 合并 1、2 号缓冲区，生成一枚完整指纹模板 */
const uint8_t Cmd_Feature_Add[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x05, 0x00, 0x09};

/* 在指纹库里搜索比对（参数里 0x64 是"库容量100"，0x00 00 是起始编号） */
const uint8_t Cmd_Feature_Check[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x08, 0x04, 0x01, 0x00, 0x00, 0x00, 0x64, 0x00, 0x72};

/* 把模板永久存到指定编号（示例是存到 5 号，编号可变，所以实际用的时候现场拼帧） */
const uint8_t Cmd_Feature_Store[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x06, 0x06, 0x01, 0x00, 0x05, 0x00, 0x13};

/* 让模块自己关机休眠（我们更喜欢直接断电，这个留作备用） */
const uint8_t Cmd_Close[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x33, 0x00, 0x37};

/* 握手：模块回一句，说明通信正常 */
const uint8_t Cmd_Try_0[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x35, 0x00, 0x39};

/* 切换波特率到 57600（我们的串口就是 57600，所以这条一般不需要再发） */
const uint8_t Cmd_Bit_Rate_57600[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x05, 0x0E, 0x04, 0x06, 0x00, 0x1E};

/* 清空全部指纹 */
const uint8_t Cmd_Delate_ALL[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x0D, 0x00, 0x11};

/* 确认波特率修改 */
const uint8_t Cmd_Return_Bit_Rate[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x0F, 0x00, 0x13};

/* 一条龙比对（0x32：采图+生成特征+搜索，一条命令全干完） */
const uint8_t Cmd_Feature_Check_2[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x08, 0x32, 0x03, 0x00, 0x00, 0x00, 0x78, 0x00, 0xB6};

/* ==========================================================================
 * 二、环形缓冲区（中断写、主循环读）
 * --------------------------------------------------------------------------
 * 生活化理解：像一条传送带，中断把字节一个个放上去，
 * 主循环在后面一个个取走。头尾指针一追一赶，绕圈跑，所以叫"环形"。
 * 好处：不需要"搬数据"，也不用担心数据被覆盖（满了就丢新的）。
 * ========================================================================== */
typedef struct {
	uint8_t buf[RING_BUF_SIZE];
	uint16_t head; /* 写入位置（中断里动） */
	uint16_t tail; /* 读取位置（主循环里动） */
} Struct_Ringbuf;

static volatile Struct_Ringbuf Struct_Ringbuf_t;

/**
 * @brief 存一个字节（在串口中断里调用）
 */
void v_Push_Buf_Ring(uint8_t Byte) {
	uint16_t next = (uint16_t)((Struct_Ringbuf_t.head + 1) % RING_BUF_SIZE);
	if (next != Struct_Ringbuf_t.tail) { /* 缓冲区没满才存，满了丢新数据 */
		Struct_Ringbuf_t.buf[Struct_Ringbuf_t.head] = Byte;
		Struct_Ringbuf_t.head = next;
	}
}

/**
 * @brief 取一个字节（在主循环里调用）
 * @return 1=取到了，0=缓冲区是空的
 */
static uint8_t u_Pop_Buf_Ring(uint8_t *p_Byte) {
	if (p_Byte == NULL) { return 0; }
	if (Struct_Ringbuf_t.head == Struct_Ringbuf_t.tail) { return 0; /* 空 */ }
	*p_Byte = Struct_Ringbuf_t.buf[Struct_Ringbuf_t.tail];
	Struct_Ringbuf_t.tail = (uint16_t)((Struct_Ringbuf_t.tail + 1) % RING_BUF_SIZE);
	return 1;
}

/**
 * @brief 清空接收缓冲（上电、开始新任务时调用，丢掉残留垃圾数据）
 */
void vFinger_Clear_Rx(void) {
	Struct_Ringbuf_t.head = 0;
	Struct_Ringbuf_t.tail = 0;
}

/* ==========================================================================
 * 三、协议帧解析器
 * --------------------------------------------------------------------------
 * ★ 这些"齿轮状态"必须放在文件作用域（而不是函数内的 static），
 *   因为我们要能从外面调用 vFinger_Parse_Reset() 把它复位。
 * ========================================================================== */
typedef enum {
	RX_WAIT_HEAD_0,	 /* 等第一个包头 0xEF */
	RX_WAIT_HEAD_1,	 /* 等第二个包头 0x01 */
	RX_WAIT_ADDR_2,	 /* 收 4 字节模块地址 */
	RX_WAIT_TYPE_3,	 /* 收包标识 */
	RX_WAIT_LEN_H_4, /* 收长度高字节 */
	RX_WAIT_LEN_L_5, /* 收长度低字节 */
	RX_WAIT_DATA_6,	 /* 收数据内容 */
	RX_WAIT_CHK_H_7, /* 收校验和高字节 */
	RX_WAIT_CHK_L_8	 /* 收校验和低字节 */
} Enum_Byte_Data;

static Enum_Byte_Data s_rx_state = RX_WAIT_HEAD_0; /* 解析器当前走到哪一步 */
static uint16_t s_buf_idx = 0;					   /* 往帧缓冲里写到第几个字节 */
static uint8_t s_addr_cnt = 0;					   /* 已经收了几个地址字节 */
static uint16_t s_pack_len = 0;					   /* 本帧总长度 */
static uint16_t s_remain_data = 0;				   /* 还剩多少数据字节 */
static uint16_t s_check_sum = 0;				   /* 自己算的校验和 */
static uint16_t s_recv_chk = 0;					   /* 收到的校验和 */

/* 收到一整帧后，把"结论"存这里，供业务层取走 */
static volatile uint8_t s_frame_ready = 0;	  /* 1 = 有一帧新的等着取 */
static volatile uint8_t s_frame_confirm = 0;  /* 确认码：0=成功 */
static volatile uint16_t s_frame_id = 0xFFFF; /* 帧里带的编号（比对成功=匹配到几号） */

/**
 * @brief 把解析器复位到"等包头"状态
 */
void vFinger_Parse_Reset(void) {
	s_rx_state = RX_WAIT_HEAD_0;
	s_buf_idx = 0;
	s_addr_cnt = 0;
	s_pack_len = 0;
	s_remain_data = 0;
	s_check_sum = 0;
	s_recv_chk = 0;
	s_frame_ready = 0;
}

/**
 * @brief 喂一个字节给解析器
 * @param p_Buf_Pack 拼帧用的缓冲区（至少 PACK_BUF_SIZE 字节）
 * @param p_Byte     这一个字节
 * @return 1 = 攒出一整帧且"指令执行成功"，0 = 还没好/这一帧是错误应答
 */
static uint8_t u_Parse_Byte(uint8_t *p_Buf_Pack, uint8_t *p_Byte) {
	uint8_t Byte = 0;

	if (p_Byte == NULL) { return 0; }
	Byte = *p_Byte;

	switch (s_rx_state) {

	/* ---------- 等包头第 1 字节 ---------- */
	case RX_WAIT_HEAD_0:
		if (Byte == 0xEF) {
			s_buf_idx = 0;
			s_addr_cnt = 0;
			s_pack_len = 0;
			s_remain_data = 0;
			s_check_sum = 0;
			p_Buf_Pack[s_buf_idx++] = Byte;
			s_rx_state = RX_WAIT_HEAD_1;
		}
		if (Byte == 0x55) { /* 模块上电后会吐 0x55，表示"我在等握手" */
			USARTx_SendString(USART3, (uint8_t *)Cmd_Try_0, sizeof(Cmd_Try_0));
			delay(10);
		}
		return 0;

	/* ---------- 等包头第 2 字节 ---------- */
	case RX_WAIT_HEAD_1:
		if (Byte == 0x01) {
			p_Buf_Pack[s_buf_idx++] = Byte;
			s_rx_state = RX_WAIT_ADDR_2;
		} else {
			s_rx_state = RX_WAIT_HEAD_0; /* 包头不对，重来 */
		}
		return 0;

	/* ---------- 收 4 字节模块地址 ---------- */
	case RX_WAIT_ADDR_2:
		p_Buf_Pack[s_buf_idx++] = Byte;
		s_addr_cnt++;
		if (s_addr_cnt >= 4) { s_rx_state = RX_WAIT_TYPE_3; }
		return 0;

	/* ---------- 收包标识（0x01 命令 / 0x07 应答） ---------- */
	case RX_WAIT_TYPE_3:
		p_Buf_Pack[s_buf_idx++] = Byte;
		s_check_sum += Byte; /* 校验和从这里开始累加 */
		s_rx_state = RX_WAIT_LEN_H_4;
		return 0;

	/* ---------- 收长度高字节 ---------- */
	case RX_WAIT_LEN_H_4:
		p_Buf_Pack[s_buf_idx++] = Byte;
		s_check_sum += Byte;
		s_pack_len += (uint16_t)(Byte << 8);
		s_rx_state = RX_WAIT_LEN_L_5;
		return 0;

	/* ---------- 收长度低字节 ---------- */
	case RX_WAIT_LEN_L_5:
		p_Buf_Pack[s_buf_idx++] = Byte;
		s_check_sum += Byte;
		s_pack_len += Byte;

		/* 长度异常（比如被干扰读到了乱码）：直接放弃这一帧，防止缓冲区溢出 */
		if (s_pack_len > (PACK_BUF_SIZE - 1)) {
			s_rx_state = RX_WAIT_HEAD_0;
			return 0;
		}
		s_remain_data = (uint16_t)(s_pack_len - 2); /* 减掉 2 字节校验和 */
		s_rx_state = RX_WAIT_DATA_6;
		return 0;

	/* ---------- 收数据内容 ---------- */
	case RX_WAIT_DATA_6:
		p_Buf_Pack[s_buf_idx++] = Byte;
		s_check_sum += Byte;
		s_remain_data--;
		if (s_remain_data == 0) { s_rx_state = RX_WAIT_CHK_H_7; }
		return 0;

	/* ---------- 收校验和高字节 ---------- */
	case RX_WAIT_CHK_H_7:
		p_Buf_Pack[s_buf_idx++] = Byte;
		s_rx_state = RX_WAIT_CHK_L_8;
		return 0;

	/* ---------- 收校验和低字节，然后判真假 ---------- */
	case RX_WAIT_CHK_L_8: {
		uint8_t pack_type;
		uint8_t confirm;

		p_Buf_Pack[s_buf_idx++] = Byte;
		s_recv_chk = (uint16_t)((p_Buf_Pack[s_buf_idx - 2] << 8) | Byte);

		s_rx_state = RX_WAIT_HEAD_0; /* 不管对错，这一帧到此结束 */

		if (s_recv_chk != s_check_sum) { return 0; /* 校验和对不上：数据被打扰过，丢弃 */ }

		pack_type = p_Buf_Pack[6]; /* 第7字节：包标识，0x07 = 应答 */
		confirm = p_Buf_Pack[9];   /* 第10字节：确认码，0x00 = 执行成功 */

		if (pack_type != 0x07) { return 0; /* 不是应答包（可能是模块自发的其它包），忽略 */ }

		/* 把结论存起来：业务层通过 uFinger_Poll_Frame() 取走 */
		s_frame_confirm = confirm;
		s_frame_id = (uint16_t)((p_Buf_Pack[10] << 8) | p_Buf_Pack[11]);
		s_frame_ready = 1;

		/* 0x00 = 这条指令模块执行成功了（不代表"指纹匹配成功"！） */
		return (confirm == 0x00) ? 1 : 0;
	}

	default:
		s_rx_state = RX_WAIT_HEAD_0;
		return 0;
	}
}

/**
 * @brief 把缓冲区里所有字节都喂给解析器，然后报告"有没有攒出一帧"
 *
 * @return -1 = 还没有完整的一帧；0x00~0xFF = 这一帧的确认码
 *
 * 业务层就靠它来判断"模块回话了没有、回的是成功还是某种错误"。
 */
int16_t uFinger_Poll_Frame(void) {
	/* 注意：用 static 而不是普通局部变量，
	   因为 128 字节的栈空间在 STM8 上太奢侈了，放静态区更安全 */
	static uint8_t pack[PACK_BUF_SIZE];
	uint8_t byte;

	while (u_Pop_Buf_Ring(&byte) == 1) {
		(void)u_Parse_Byte(pack, &byte);
	}

	if (s_frame_ready) {
		s_frame_ready = 0;
		return (int16_t)s_frame_confirm;
	}
	return -1;
}

/**
 * @brief 上一帧里带的指纹编号
 */
uint16_t uFinger_Get_Last_Id(void) { return s_frame_id; }

/* ==========================================================================
 * 四、电源控制
 * --------------------------------------------------------------------------
 * 指纹模块是整块板子上最耗电的器件之一（几十毫安），
 * 不用的时候必须断电，否则几节干电池撑不了多久。
 *
 * 硬件：PB1 接 PNP 三极管基极。PB1 拉低 -> 三极管导通 -> 模块得电。
 * ========================================================================== */
void Finger_PowerOn(void) {
	GPIO_ResetBits(GPIOB, GPIO_Pin_1);
	delay(100); /* 模块启动要时间，等它稳定（手册要求>100ms） */
}

void Finger_PowerOff(void) { GPIO_SetBits(GPIOB, GPIO_Pin_1); } /* 拉低 PB1，模块关闭 */

/**
 * @brief 初始化电源控制脚：默认断电
 */
void vFinger_Init(void) {
	GPIO_Init(GPIOB, GPIO_Pin_1, GPIO_Mode_Out_PP_High_Fast);
	Finger_PowerOff();
	vFinger_Clear_Rx();
	vFinger_Parse_Reset();
}

/* ===== 本文件到此结束：旧的阻塞版代码已于整理时删除 ===== */
