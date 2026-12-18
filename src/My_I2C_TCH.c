#include "My_I2C_TCH.h"
#include "My_Beep.h"
#include "My_Finger.h"
#include "My_Motor.h"
#include "My_Other.h"
#include "stm8l15x.h"
#include "stm8l15x_gpio.h"

// ====================== 寄存器与命令定义 ======================

#define TSM12_REG_SENS_BASE 0x02 // 灵敏度寄存器基地址 0x02~0x07

#define TSM12_REG_CTRL1 0x08 // 中断/扫描模式控制
#define TSM12_REG_CTRL2 0x09 // 复位/休眠控制

#define TSM12_REG_Ref_rst1 0x0A
#define TSM12_REG_Ref_rst2 0x0B

#define TSM12_REG_Ch_hold1 0x0C
#define TSM12_REG_Ch_hold2 0x0D

#define TSM12_REG_Cal_hold1 0x0E
#define TSM12_REG_Cal_hold2 0x0F

#define TSM12_REG_OUTPUT1 0x10 // CH1~CH4 按键状态
#define TSM12_REG_OUTPUT2 0x11 // CH5~CH8 按键状态
#define TSM12_REG_OUTPUT3 0x12 // CH9~CH12 按键状态

/*=================================================================================*/

// ====================== 引脚配置 ======================
#define TSM12_SCL_PORT GPIOF
#define TSM12_SCL_PIN GPIO_Pin_1 // PF1 = SCL
#define TSM12_SDA_PORT GPIOF
#define TSM12_SDA_PIN GPIO_Pin_0 // PF0 = SDA

// ====================== TSM12 设备地址 ======================
// ID_SEL 引脚接 GND 时使用此地址
#define TSM12_ADDR_WRITE 0xD0
#define TSM12_ADDR_READ 0xD1

// ========================================= 通道转换成数字 =========================================

// ====================== 电平控制宏 ======================
// 开漏模式：输出高=释放总线（外部上拉拉高），输出低=拉低总线
#define SCL_HIGH() GPIO_SetBits(TSM12_SCL_PORT, TSM12_SCL_PIN)
#define SCL_LOW() GPIO_ResetBits(TSM12_SCL_PORT, TSM12_SCL_PIN)
#define SDA_HIGH() GPIO_SetBits(TSM12_SDA_PORT, TSM12_SDA_PIN)
#define SDA_LOW() GPIO_ResetBits(TSM12_SDA_PORT, TSM12_SDA_PIN)
#define SDA_READ() GPIO_ReadInputDataBit(TSM12_SDA_PORT, TSM12_SDA_PIN)

// ====================== 底层 I2C 模拟 ======================
/**
 * @brief GPIO 初始化：开漏输出模式，适配 I2C 双向通信
 * @note 外部必须接 4.7K 上拉电阻到 VCC
 */
static void TSM12_I2C_Init(void) {
	// 配置为开漏输出+低速，开漏模式下可直接读取引脚电平，无需切模式
	GPIO_Init(TSM12_SCL_PORT, TSM12_SCL_PIN, GPIO_Mode_Out_OD_Low_Slow);
	GPIO_Init(TSM12_SDA_PORT, TSM12_SDA_PIN, GPIO_Mode_Out_OD_Low_Slow);

	GPIO_Init(GPIOB, GPIO_Pin_3, GPIO_Mode_Out_PP_Low_Slow);

	// 初始释放总线，空闲状态
	SCL_HIGH();
	SDA_HIGH();
}

/**
 * @brief 发送 I2C 起始信号
 * 条件：SCL 高电平时，SDA 下降沿
 */
static void I2C_Start(void) {
	SDA_HIGH();
	SCL_HIGH();
	delay(1);
	SDA_LOW(); // 起始：SDA先拉低
	delay(1);
	SCL_LOW(); // 拉低SCL，钳住总线准备发数据
	delay(1);
}

/**
 * @brief 发送 I2C 停止信号
 * 条件：SCL 高电平时，SDA 上升沿
 */
static void I2C_Stop(void) {
	SDA_LOW();
	SCL_HIGH();
	delay(1);
	SDA_HIGH(); // 停止：SDA后拉高
	delay(1);
}

/**
 * @brief 等待从机应答
 * @return 0=应答成功，1=无应答
 */
static uint8_t I2C_WaitAck(void) {
	uint8_t ack_flag;

	SDA_HIGH(); // 主机释放SDA，等待从机拉低
	delay(1);
	SCL_HIGH();
	delay(1);

	ack_flag = (uint8_t)((SDA_READ() == RESET) ? 0 : 1);

	SCL_LOW();
	delay(1);
	return ack_flag;
}

/**
 * @brief 主机发送应答 ACK（连续读取时，非最后一个字节用）
 */
static void I2C_SendAck(void) {
	SDA_LOW();
	delay(1);
	SCL_HIGH();
	delay(1);
	SCL_LOW();
	SDA_HIGH(); // 释放总线
}

/**
 * @brief 主机发送非应答 NACK（读取最后一个字节用）
 */
static void I2C_SendNack(void) {
	SDA_HIGH();
	delay(1);
	SCL_HIGH();
	delay(1);
	SCL_LOW();
}

/**
 * @brief 发送 1 个字节，高位在前
 * @param data 要发送的字节
 */
static void I2C_SendByte(uint8_t data) {
	uint8_t i;
	for (i = 0; i < 8; i++) {
		if (data & 0x80) SDA_HIGH();
		else SDA_LOW();

		data <<= 1;
		delay(1);
		SCL_HIGH();
		delay(1);
		SCL_LOW();
		delay(1);
	}
}

/**
 * @brief 接收 1 个字节，高位在前
 * @return 读到的字节
 */
static uint8_t I2C_ReadByte(void) {
	uint8_t i, data = 0;
	SDA_HIGH(); // 释放SDA，准备读取

	for (i = 0; i < 8; i++) {
		data <<= 1;
		SCL_HIGH();
		delay(1);

		if (SDA_READ() == SET) data |= 0x01;

		SCL_LOW();
		delay(1);
	}
	return data;
}

// ====================== 寄存器读写接口 ======================
/**
 * @brief 写单个寄存器
 * @param reg_addr 寄存器地址
 * @param data 要写入的数据
 * @return 0=成功，非0=通信失败
 */
static uint8_t TSM12_WriteReg(uint8_t reg_addr, uint8_t data) {
	I2C_Start();
	I2C_SendByte(TSM12_ADDR_WRITE);
	if (I2C_WaitAck() != 0) {
		I2C_Stop();
		return 1;
	}

	I2C_SendByte(reg_addr);
	if (I2C_WaitAck() != 0) {
		I2C_Stop();
		return 2;
	}

	I2C_SendByte(data);
	if (I2C_WaitAck() != 0) {
		I2C_Stop();
		return 3;
	}

	I2C_Stop();
	return 0;
}

/**
 * @brief 连续读取多个寄存器
 * @param reg_start 起始寄存器地址
 * @param buf 接收缓冲区
 * @param len 读取长度
 * @return 0=成功，非0=通信失败
 */
static uint8_t TSM12_ReadRegs(uint8_t reg_start, uint8_t *buf, uint8_t len) {
	uint8_t i;

	I2C_Start();
	I2C_SendByte(TSM12_ADDR_WRITE);
	if (I2C_WaitAck() != 0) {
		I2C_Stop();
		return 1;
	}
	I2C_SendByte(reg_start);
	if (I2C_WaitAck() != 0) {
		I2C_Stop();
		return 2;
	}

	I2C_Start();
	I2C_SendByte(TSM12_ADDR_READ);
	if (I2C_WaitAck() != 0) {
		I2C_Stop();
		return 3;
	}

	for (i = 0; i < len; i++) {
		buf[i] = I2C_ReadByte();
		if (i == len - 1) {
			I2C_SendNack();
		} else {
			I2C_SendAck();
		}
	}

	I2C_Stop();
	return 0;
}

// ====================== 对外业务接口 ======================
/**
 * @brief TSM12 初始化
 * @return 0=成功，非0=失败
 */
uint8_t TSM12_Init(void) {
	uint8_t ret;
	uint8_t reg = TSM12_REG_SENS_BASE;
	TSM12_I2C_Init();

	// 1. 软件复位,等待复位完成
	delay(100);
	ret = TSM12_WriteReg(TSM12_REG_CTRL2, 0x0F); /*0000 rst sleep 11   dafault:00000111,0x07*/
	if (ret != 0) return 1;
	delay(100);
	ret = TSM12_WriteReg(TSM12_REG_CTRL2, 0x07); /*0000 rst sleep 11   dafault:00000111,0x07*/
	if (ret != 0) return 1;
	// 2. 配置 12 通道灵敏度（共6个寄存器，每寄存器控制2个通道）
	for (reg = TSM12_REG_SENS_BASE; reg <= TSM12_REG_SENS_BASE + 5; reg++) {
		ret = TSM12_WriteReg(reg, 0x99);
	} /*1000 1000 上下限度  厚度[2:0] 上下限度 厚度[2:0]      dafault:1011 1011*/
	if (ret != 0) return 2;
	// 3. 配置扫描模式：正常速率+中等灵敏度
	ret = TSM12_WriteReg(TSM12_REG_CTRL1, 0x22);
	/*0 01 00 010,MS::0自动切换
	 * ,1快速扫描;FTC[1:0]:代表上电后快速校准阶段持续时间,00:5s,01:10s;11:20s;ILC[1:0]:-`00`：中间、高电平都触发中断,01.都触发;10：中间、高触发-11:仅高电平触发（触摸更强才出中断） RTC[2:0]:默认 `011`
	 * → 3 + 2= 5个周期。数值越大，响应越慢、抗干扰越强；数值越小，触摸反应越快dafault:0 01 00 010*/
	if (ret != 0) return 3;
	// 开启所有通道
	ret = TSM12_WriteReg(TSM12_REG_Ch_hold1, 0x00);
	ret = TSM12_WriteReg(TSM12_REG_Ch_hold2, 0x00);
	if (ret != 0) return 4;

	// 4. 校准基线
	ret = TSM12_WriteReg(TSM12_REG_Ref_rst1, 0x00);
	ret = TSM12_WriteReg(TSM12_REG_Ref_rst2, 0x00);
	if (ret != 0) return 5;

	return ret;
}

/**
 * @brief 进入低功耗休眠模式
 * @return 0=成功，非0=失败
 */
void TSM12_EnterLowPower(void) {
	TSM12_WriteReg(TSM12_REG_CTRL1, 0x22);
	TSM12_WriteReg(TSM12_REG_CTRL2, 0x07);
	TSM12_WriteReg(TSM12_REG_Ch_hold1, 0xEF);
	TSM12_WriteReg(TSM12_REG_Ch_hold2, 0x0F);
}

/**
 * @brief 退出低功耗模式（唤醒后调用）
 *
 */
void TSM12_ExitLowPower(void) {
	// 恢复正常扫描模式，响应更快
	TSM12_WriteReg(TSM12_REG_CTRL1, 0xA2);
	TSM12_WriteReg(TSM12_REG_CTRL2, 0x03);
	TSM12_WriteReg(TSM12_REG_Ch_hold1, 0xEF);
	TSM12_WriteReg(TSM12_REG_Ch_hold2, 0x0F);
}

/**
 * @brief 读取全部 12 通道按键状态
 * @param key_buf 接收缓冲区，长度至少3字节
 *                key_buf[0] = CH1~CH4
 *                key_buf[1] = CH5~CH8
 *                key_buf[2] = CH9~CH12
 * @return 0=成功，非0=失败
 */
uint8_t TSM12_ReadAllKeys(uint8_t *key_buf) { return TSM12_ReadRegs(TSM12_REG_OUTPUT1, key_buf, 3); }

/**
 * @brief 获取当前唯一按下的通道
 * @param key_buf TSM12 读出的3字节状态缓冲区
 * @return 0：无按键；1~12：单键通道号；0xFF：多键同时按下
 */
uint8_t TSM12_GetSingleKey(const uint8_t *key_buf) {
	uint8_t press_cnt = 0;
	uint8_t pressed_ch = 0;
	uint8_t i;

	for (i = 1; i <= 12; i++) {
		uint8_t reg_idx = (i - 1U) / 4U;
		uint8_t shift = ((i - 1U) % 4U) * 2U;

		if ((key_buf[reg_idx] >> shift) & 0x03U) {
			press_cnt++;
			pressed_ch = i;
			if (press_cnt > 1U) { return 0xFFU; }
		}
	}

	return (press_cnt == 1U) ? pressed_ch : 0U;
}

/**
 * @brief
 *
 * @param key
 *
 * @return uint8_t 非0=转换后数字,0xFF=超出范围
 */
static uint8_t key_to_num(uint8_t key) {
	// 数组下标 = TSM12 通道号，数组值 = 对应的数字；0xFF 表示不是数字键
	const uint8_t key_map[13] = {
		0xFF, // 通道 0：未使用
		0xFF, // 通道 1：功能键 X
		7,	  // 通道 2：数字 7
		4,	  // 通道 3：数字 4
		1,	  // 通道 4：数字 1
		2,	  // 通道 5：数字 2
		0,	  // 通道 6：数字 0
		8,	  // 通道 7：数字 8
		5,	  // 通道 8：数字 5
		3,	  // 通道 9：数字 3
		6,	  // 通道 10：数字 6
		9,	  // 通道 11：数字 9
		0xFF  // 通道 12：功能键 Y
	};
	return key_map[key];
}

/**
 * @brief 输入2位数字拼成指纹编号，完成后自动返回主循环
 *
 *
 * @return uint8_t
 */
uint8_t add_finger_process(void) {
	uint8_t ret;
	uint8_t pressed;
	uint8_t num_buf[2];	 // 存两位数字：十位、个位
	uint8_t num_idx = 0; // 当前输到第几位
	uint8_t finger_id;
	uint8_t key_idx = 0; // 清空主按键缓存，避免互相干扰
	uint8_t key_data[3];
	uint8_t wait_release = 0;
	// 输完2位就自动退出，不会死在里面
	while (num_idx <= 2) {
		ret = TSM12_ReadAllKeys(key_data);
		if (ret != 0) continue; // 读取失败直接跳过

		pressed = TSM12_GetSingleKey(key_data);

		// 情况1：没有按键 → 标记已松手
		if (pressed == 0) {
			wait_release = 1;
			continue;
		} else if (pressed == 0xFF) {
			// 情况2：多键同时按 → 报错一次
			if (wait_release == 1) v_Beep_Error();
			wait_release = 0;
			continue;
		} else {
			// 情况3：有效单键按下（只在松手后第一次触发）
			if (wait_release == 1) {
				uint8_t num = key_to_num(pressed);
				num_buf[num_idx] = num;
				num_idx++;
				v_Beep_Short();
				wait_release = 0;
			}
		}
	}

	// 两位拼成最终指纹编号：十位*10 + 个位
	finger_id = num_buf[0] * 10 + num_buf[1];
	return vFinger_ADD(finger_id);
}
// /**
//  * @brief 模块无限循环键搜索
//  *
//  */
// void v_touch_module_infinite_loop_key_search(void)
// {
//     uint8_t ret;
//     uint8_t pressed;
//     uint8_t key_buf[8];       // 按键输入缓存：7位密码 + 第8位命令位
//     uint8_t key_idx = 0;      // 当前输入到第几位
//     uint8_t wait_release = 1; // 松手检测标志：1=已松手，可以按下次
//     uint8_t key_data[3];      // 返回的通道数据,三字节
//     const uint8_t key_password[] = {key_password_num_x, key_password_num_0, key_password_num_8, key_password_num_0, key_password_num_5, key_password_num_0, key_password_num_1, key_password_num_y};

//     while (1)
//     {
//         // 休眠放这里，按键中断唤醒
//         // halt();
//         ret = TSM12_ReadAllKeys(key_data);
//         if (ret != 0)
//             continue; // 读失败直接跳过本轮
//         pressed = TSM12_GetSingleKey(key_data);
//         // ========== 1. 没有按键 ==========
//         if (pressed == 0)
//         {
//             wait_release = 1;
//             continue;
//         }
//         // ========== 2. 多键同时按 ==========
//         if (pressed == 0xFF)
//         {
//             if (wait_release)
//                 v_Beep_Error();
//             wait_release = 0;
//             continue;
//         }
//         // ========== 3. 有效单键按下 ==========
//         // 只有刚按下（之前是松手状态）才处理，防止按住重复触发
//         if (wait_release)
//         {
//             key_buf[key_idx] = pressed;
//             key_idx++;
//             v_Beep_Short();
//             wait_release = 0;

//             // 输满8位 → 校验密码//*+6+*
//             if (key_idx == 8)
//             {
//                 if (memcmp(key_password, key_buf, 8) == 0)
//                 {
//                     // 密码正确，判断命令位
//                     if (key_buf[7] == key_password_num_y)
//                     {
//                         // 命令：解锁
//                         v_Motor_Unlock();
//                         delay(10000);
//                         v_Motor_lock();
//                     }
//                     else if (key_buf[7] == key_password_num_x)
//                     {
//                         // 命令：进入添加指纹子流程
//                         add_finger_process();
//                     }
//                 }
//                 else
//                 {
//                     // 密码错误
//                     v_Beep_Error();
//                 }

//                 // 无论对错，输完8位都清空，重新开始
//                 key_idx = 0;
//             }
//         }
//     }
// }
