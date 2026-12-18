#include "My_Finger.h"
#include "My_Beep.h"
#include "My_Other.h"
#include "My_Usart.h"
#include "stm8l15x.h"
#include <stddef.h>

typedef struct {
	uint8_t buf[RING_BUF_SIZE];
	uint16_t head; // 写入位置（中断写）
	uint16_t tail; // 读取位置（主循环读）
} Struct_Ringbuf;
static volatile Struct_Ringbuf Struct_Ringbuf_t;

typedef enum {
	RX_WAIT_HEAD_0,	 // 等第一个包头 0xEF
	RX_WAIT_HEAD_1,	 // 等第二个包头 0x01
	RX_WAIT_ADDR_2,	 // 收4字节模块地址
	RX_WAIT_TYPE_3,	 // 收包标识
	RX_WAIT_LEN_H_4, // 收包长度高字节
	RX_WAIT_LEN_L_5, // 收包长度低字节
	RX_WAIT_DATA_6,	 // 收包内容
	RX_WAIT_CHK_H_7, // 收校验和高字节
	RX_WAIT_CHK_L_8, // 收校验和低字节
	RX_WAIT_CHK_SUCCEED_9
} Enum_Byte_Data;

typedef enum { Try_0, Photo_1, Feature_Build_2, Feature_Check_3, State_Ok_4, State_Error_5 } Enum_State;

// 采图
const uint8_t Cmd_Photo_1[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x01, 0x00, 0x05};
// 生成特征到 1 号缓冲区
const uint8_t Cmd_Feature_Build_2[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x02, 0x01, 0x00, 0x08};
// 生成特征到 2 号缓冲区
const uint8_t Cmd_Feature_Build_2_2[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x02, 0x02, 0x00, 0x09};
// 合并两次特征，生成完整指纹模板
const uint8_t Cmd_Feature_Add[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x05, 0x00, 0x09};
// 在指纹库里搜索比对
const uint8_t Cmd_Feature_Check[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x08, 0x04, 0x01, 0x00, 0x00, 0x00, 0x64, 0x00, 0x72};
// 把模板永久存到指定 ID 号比如存到第 5 号指纹位置：
const uint8_t Cmd_Feature_Store[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x06, 0x06, 0x01, 0x00, 0x05, 0x00, 0x13};
// 关机休眠
const uint8_t Cmd_Close[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x33, 0x00, 0x37};
// 握手指令
const uint8_t Cmd_Try_0[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x35, 0x00, 0x39};
// 设置波特率57600
const uint8_t Cmd_Bit_Rate_57600[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x05, 0x0E, 0x04, 0x06, 0x00, 0x1E};
// 清空所有指纹
const uint8_t Cmd_Delate_ALL[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x0D, 0x00, 0x11};
// 确认波特率
const uint8_t Cmd_Return_Bit_Rate[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x0F, 0x00, 0x13};
// 一条龙服务,直接尝试
const uint8_t Cmd_Feature_Check_2[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x08, 0x32, 0x03, 0x00, 0x00, 0x00, 0x78, 0x00, 0xB6};

// 指纹模块上电（PB1控制PnP三极管，低电平导通）
void Finger_PowerOn(void) {
	GPIO_ResetBits(GPIOB, GPIO_Pin_1); // 拉低PB1，三极管导通，指纹上电
	// 等待模块上电稳定
	delay(100);
}

// 指纹模块断电
void Finger_PowerOff(void) {
	GPIO_SetBits(GPIOB, GPIO_Pin_1); // 拉高PB1，三极管截止，指纹断电
}
/**
 * @brief
 *
 */
void vFinger_Init(void) {
	// 初始化PB1为推挽输出，默认拉高（指纹断电）
	GPIO_Init(GPIOB, GPIO_Pin_1, GPIO_Mode_Out_PP_High_Fast); // pnp三极管
	// 上电默认断电，需要时再开
	Finger_PowerOff();
}

/**
 * @brief // 中断中调用：字节入队
 *
 * @param Byte
 */
void v_Push_Buf_Ring(uint8_t Byte) {
	uint16_t next = (Struct_Ringbuf_t.head + 1) % RING_BUF_SIZE;
	if (next != Struct_Ringbuf_t.tail) { // 缓冲区未满
		Struct_Ringbuf_t.buf[Struct_Ringbuf_t.head] = Byte;
		Struct_Ringbuf_t.head = next;
	}
}

/**
 * @brief // 循环调用：字节出队，返回1表示成功取到
 *
 * @param p_Byte
 * @return uint8_t
 */
static uint8_t u_Pop_Buf_Ring(uint8_t *p_Byte) {
	if (p_Byte == NULL) return 0;
	if (Struct_Ringbuf_t.head == Struct_Ringbuf_t.tail) return 0; // 缓冲区空
	// 把缓冲区的数据写到用户传入的指针里
	*p_Byte = Struct_Ringbuf_t.buf[Struct_Ringbuf_t.tail];
	Struct_Ringbuf_t.tail = (Struct_Ringbuf_t.tail + 1) % RING_BUF_SIZE;
	return 1;
}

/**
 * @brief 进行数据帧接收,如果数据帧正确返回1,,数据帧错误返回0
 *
 * @param p_Buf_Pack
 * @param p_Byte
 * @return uint8_t
 */
static uint8_t u_Parse_Byte(uint8_t *p_Buf_Pack, uint8_t *p_Byte) {
	static uint16_t g_buf_idx = 0;							 // 数组下标
	static uint8_t g_addr_cnt = 0;							 // 4个FF数量,
	static uint16_t g_pack_len = 0;							 // 长度
	static uint16_t g_remain_data = 0;						 // 指令字节
	static uint16_t g_check_sum = 0;						 // 前几个数据累加校验和
	static uint16_t recv_chk = 0;							 // 接收校验和
	static Enum_Byte_Data Enum_Byte_Data_t = RX_WAIT_HEAD_0; // 数据帧字节
	uint8_t Byte = 0;
	if (p_Byte == NULL) { return 0; } // 出错，直接返回
	Byte = *p_Byte;
	switch (Enum_Byte_Data_t) {
	case RX_WAIT_HEAD_0:
		if (Byte == 0xEF) {
			g_buf_idx = 0;
			g_addr_cnt = 0;
			g_pack_len = 0;
			g_remain_data = 0;
			g_check_sum = 0;
			p_Buf_Pack[(g_buf_idx)++] = Byte;
			Enum_Byte_Data_t = RX_WAIT_HEAD_1; // 01变01
		}
		if (Byte == 0x55) {
			USARTx_SendString(USART3, (uint8_t *)Cmd_Try_0,
							  sizeof(Cmd_Try_0)); // 发送握手
			delay(10);
		}
		return 0;

	case RX_WAIT_HEAD_1:
		if (Byte == 0x01) {
			p_Buf_Pack[(g_buf_idx)++] = Byte;
			Enum_Byte_Data_t = RX_WAIT_ADDR_2; // 01变02
		} else {
			Enum_Byte_Data_t = RX_WAIT_HEAD_0; // 包头不对，复位
		}
		return 0;

	case RX_WAIT_ADDR_2:
		p_Buf_Pack[(g_buf_idx)++] = Byte;
		(g_addr_cnt)++;
		if (g_addr_cnt >= 4) {

			Enum_Byte_Data_t = RX_WAIT_TYPE_3; // 02变03
		}

		return 0;

	case RX_WAIT_TYPE_3:
		p_Buf_Pack[(g_buf_idx)++] = Byte;
		g_check_sum += Byte;				// 校验从包标识开始累加
		Enum_Byte_Data_t = RX_WAIT_LEN_H_4; // 03变04
		return 0;

	case RX_WAIT_LEN_H_4:
		p_Buf_Pack[(g_buf_idx)++] = Byte;
		g_check_sum += Byte;
		g_pack_len += Byte;
		Enum_Byte_Data_t = RX_WAIT_LEN_L_5; // 04变05
		return 0;

	case RX_WAIT_LEN_L_5:
		p_Buf_Pack[(g_buf_idx)++] = Byte;
		g_check_sum += Byte;
		g_pack_len += Byte;
		g_remain_data = g_pack_len - 2;	   // 减去2字节校验，纯内容长度
		Enum_Byte_Data_t = RX_WAIT_DATA_6; // 05变06
		return 0;

	case RX_WAIT_DATA_6:
		p_Buf_Pack[(g_buf_idx)++] = Byte;
		g_check_sum += Byte;
		(g_remain_data)--;
		if (g_remain_data == 0) { Enum_Byte_Data_t = RX_WAIT_CHK_H_7; }
		return 0;

	case RX_WAIT_CHK_H_7:
		p_Buf_Pack[(g_buf_idx)++] = Byte;
		Enum_Byte_Data_t = RX_WAIT_CHK_L_8;
		return 0;

	case RX_WAIT_CHK_L_8: {
		p_Buf_Pack[(g_buf_idx)++] = Byte;

		recv_chk = (p_Buf_Pack[(g_buf_idx)-2] << 8) | Byte;

		if (recv_chk == g_check_sum) {		   // 如果接收数据包校验和正确
			uint8_t pack_type = p_Buf_Pack[6]; // 第7字节：包标识
			uint8_t confirm = p_Buf_Pack[9];   // 第10字节：应答确认码
			if (pack_type == 0x07) {
				switch (confirm) {
				case 0x00:
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 1; // 接收数据帧正常,不代表指纹验证通过
				case 0x01:
					// 收包错误/校验失败
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 0;
				case 0x02:
					// 传感器上无指纹
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 0;
				case 0x03:
					// 采图失败
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 0;
				case 0x07:
					// 特征点太少,失败
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 0;
				case 0x09:
					// 陌生人指纹
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 0;
				default:
					Enum_Byte_Data_t = RX_WAIT_HEAD_0;
					return 0;
				}
			}
			break;
		}
		Enum_Byte_Data_t = RX_WAIT_HEAD_0; // 无论校验是否正确
		break;
	}
	default:
		Enum_Byte_Data_t = RX_WAIT_HEAD_0;
		break;
	}
	return 0;
}

static Enum_State finger_state = Photo_1;
static uint32_t finger_start_time = 0;

// 放在 My_Finger.c 里
void vFinger_Run_Reset(void) {
	// 复位指纹识别状态机，下次调用重新开始
	finger_state = Photo_1;
	finger_start_time = 0;
	// 清空串口环形缓冲区，避免残留数据干扰
	Struct_Ringbuf_t.head = Struct_Ringbuf_t.tail = 0;
}

// 非阻塞指纹识别： 识别指纹成功返回1，正在识别返回0，超时返回-1
int8_t vFinger_Run_NonBlock(void) {
	uint8_t byte;

	// 第一次进入该状态，发送握手命令
	if (finger_state == Photo_1 && finger_start_time == 0) {
		USARTx_SendString(USART3, (uint8_t *)Cmd_Try_0, sizeof(Cmd_Try_0));
		finger_start_time = get_systick();
	}

	// 处理接收数据
	while (u_Pop_Buf_Ring(&byte) == 1) {
		static uint8_t pack_buf[PACK_BUF_SIZE];
		if (u_Parse_Byte(pack_buf, &byte) == 1) {
			switch (finger_state) {
			case Photo_1:
				USARTx_SendString(USART3, Cmd_Photo_1, sizeof(Cmd_Photo_1));
				finger_state = Feature_Build_2;
				break;
			case Feature_Build_2:
				USARTx_SendString(USART3, Cmd_Feature_Build_2, sizeof(Cmd_Feature_Build_2));
				finger_state = Feature_Check_3;
				break;
			case Feature_Check_3:
				USARTx_SendString(USART3, Cmd_Feature_Check, sizeof(Cmd_Feature_Check));
				finger_state = State_Ok_4;
				break;
			case State_Ok_4:
				finger_state = Photo_1; // 复位状态机
				finger_start_time = 0;
				return 1; // 识别成功
			default:
				finger_state = Photo_1;
				finger_start_time = 0;
				return -1;
			}
		}
	}

	// 超时判断
	if (get_systick() - finger_start_time > 500) {
		finger_state = Photo_1;
		finger_start_time = 0;
		return -1;
	}

	return 0; // 还在识别中
}

/**
 * @brief // 删除所有指纹
 *
 * @return uint8_t 返回为0,超时,失败,返回1,成功
 */
uint8_t vFinger_Delate_All(void) {
	uint8_t Byte = 0;					// 接收的字节,
	uint16_t s_systick = get_systick(); // 开始的时间
	uint8_t Buf_Pack[32] = {0};			// 正确数据帧字节缓存
	uint8_t cnt = 0;
	USARTx_SendString(USART3, (uint8_t *)Cmd_Try_0,
					  sizeof(Cmd_Try_0)); // 发送握手
	delay(10);
	for (;;) {
		while (u_Pop_Buf_Ring(&Byte) == 1) // 当接收到新字节,如果有数据
		{
			if (u_Parse_Byte(Buf_Pack,
							 &Byte) == 1) // 进行数据帧接收,接收数据帧正常返回1,未识别到指纹返回0
			{
				if (cnt == 0) {
					USARTx_SendString(USART3, (uint8_t *)Cmd_Delate_ALL,
									  sizeof(Cmd_Delate_ALL)); // 发送删除
					cnt++;
					continue;
				} else {
					v_Beep_Short(); // 播放音频
					return 1;		// 成功解锁
				}
			}
		}
		if (get_systick() - s_systick > 5000) // 当超时
		{
			v_Beep_Error(); // 播放音频
			return 0;
		}
	}
}
enum Enum_State_Add_Finger_State { Enum_State_Photo_1, Enum_State_Feature_Build_2, Enum_State_Feature_Build_2_2, Enum_State_Feature_Add, Enum_State_Feature_Store, Enum_State_Feature_Succeed };
enum Enum_State_Add_Finger_State MyEnum_Add_Finger_State = Enum_State_Photo_1;

/**
 * @brief 添加指纹
 *
 * @param i
 * @return uint8_t // 返回为0,超时,失败,返回1,成功
 */
uint8_t vFinger_ADD(uint8_t i) {
	uint8_t Byte = 0;																								  // 接收的字节,
	uint16_t s_systick = get_systick();																				  // 开始的时间
	uint8_t cnt = 0;																								  // 采图次数
	uint8_t Buf_Pack[PACK_BUF_SIZE] = {0};																			  // 正确数据帧字节缓存
	uint8_t Buf_Pack_TX[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x06, 0x06, 0x01, 0x00, 05, 0x00, 0x13}; // 要发送存的命令,
																													  // len06:add06:buf:00:idx:chk:chk
	Buf_Pack_TX[12] = i;
	i = (uint8_t)(1 + 6 + 6 + 1 + i);
	Buf_Pack_TX[14] = i;
	USARTx_SendString(USART3, (uint8_t *)Cmd_Try_0,
					  sizeof(Cmd_Try_0)); // 发送握手
	delay(10);
	for (;;) {
		while (u_Pop_Buf_Ring(&Byte) == 1) {
			// ======================= 状态1: 接收到新字节 ======================= //
			if (u_Parse_Byte(Buf_Pack, &Byte) == 1) {
				// ======================= 状态1: 接收到完整帧======================= //
				switch (MyEnum_Add_Finger_State) {
				case Enum_State_Photo_1:
					USARTx_SendString(USART3, (uint8_t *)Cmd_Photo_1, sizeof(Cmd_Photo_1));
					if (cnt == 0) {
						cnt++;
						MyEnum_Add_Finger_State = Enum_State_Feature_Build_2;
					} else {

						MyEnum_Add_Finger_State = Enum_State_Feature_Build_2_2;
					}
					continue;

				case Enum_State_Feature_Build_2:
					USARTx_SendString(USART3, (uint8_t *)Cmd_Feature_Build_2, sizeof(Cmd_Feature_Build_2));
					MyEnum_Add_Finger_State = Enum_State_Photo_1;
					continue;

				case Enum_State_Feature_Build_2_2:
					USARTx_SendString(USART3, (uint8_t *)Cmd_Feature_Build_2_2, sizeof(Cmd_Feature_Build_2_2));
					MyEnum_Add_Finger_State = Enum_State_Feature_Add;
					continue;

				case Enum_State_Feature_Add:
					USARTx_SendString(USART3, (uint8_t *)Cmd_Feature_Add, sizeof(Cmd_Feature_Add));
					MyEnum_Add_Finger_State = Enum_State_Feature_Store;
					continue;

				case Enum_State_Feature_Store:
					USARTx_SendString(USART3, (uint8_t *)Buf_Pack_TX,
									  sizeof(Buf_Pack_TX)); // 发送握手
					MyEnum_Add_Finger_State = Enum_State_Feature_Succeed;
					continue;

				case Enum_State_Feature_Succeed:

					MyEnum_Add_Finger_State = Enum_State_Photo_1;
					v_Beep_Short(); // 播放音频
					return 1;		// 成功解锁
				}
				s_systick = get_systick(); // 重置时间
			}
		}
		if (get_systick() - s_systick > 5000) // 当超时
		{
			v_Beep_Error(); // 播放音频
			return 0;
		}
	}
}

/************************ AM160 指令打包发送 ************************/
// 打包并发送命令包
// cmd: 指令码，data: 参数缓冲区，data_len: 参数长度
// void am160_send_cmd(uint8_t cmd, uint8_t *data, uint8_t data_len)
// {
//     uint8_t tx_buf[64];
//     uint16_t check_sum = 0;
//     uint16_t pack_len;
//     uint8_t idx = 0;

//     // 固定包头
//     tx_buf[idx++] = 0xEF;
//     tx_buf[idx++] = 0x01;
//     // 默认模块地址 0xFFFFFFFF
//     tx_buf[idx++] = 0xFF;
//     tx_buf[idx++] = 0xFF;
//     tx_buf[idx++] = 0xFF;
//     tx_buf[idx++] = 0xFF;
//     // 包标识：命令包
//     tx_buf[idx++] = 0x07;
//     check_sum += 0x07;

//     // 包长度 = 1字节指令码 + 参数长度 + 2字节校验和
//     pack_len = 1 + data_len + 2;
//     tx_buf[idx++] = (pack_len >> 8) & 0xFF;
//     tx_buf[idx++] = pack_len & 0xFF;
//     check_sum += (pack_len >> 8) & 0xFF;
//     check_sum += pack_len & 0xFF;

//     // 指令码
//     tx_buf[idx++] = cmd;
//     check_sum += cmd;

//     // 参数数据
//     for (uint8_t i = 0; i < data_len; i++)
//     {
//         tx_buf[idx++] = data[i];
//         check_sum += data[i];
//     }

//     // 校验和（高字节在前）
//     tx_buf[idx++] = (check_sum >> 8) & 0xFF;
//     tx_buf[idx++] = check_sum & 0xFF;

//     uart1_send_buf(tx_buf, idx);
// }
