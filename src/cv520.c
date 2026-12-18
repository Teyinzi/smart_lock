#include "cv520.h"
#include "stm8l15x.h"

volatile uint8_t uid[4];
const uint8_t myuid[4] = {0x94, 0xf9, 0x8a, 0x8e};
volatile uint8_t atqa[2];

void nfc_nrstpd_un(void) //
{
	GPIO_SetBits(GPIOF, GPIO_Pin_7);
}

void nfc_nrstpd_down(void) // 电机休眠
{
	GPIO_ResetBits(GPIOF, GPIO_Pin_7);
}

// PB4 片选,PB5 SCK,PB6 MOSI,PB7 MISO
void MySPI_W_SS(uint8_t BitValue)
{
    GPIO_WriteBit(GPIOB, GPIO_Pin_4, (BitAction)BitValue); // 根据BitValue，设置SS引脚的电平
}
void MySPI_W_SCK(uint8_t BitValue)
{
    GPIO_WriteBit(GPIOB, GPIO_Pin_5, (BitAction)BitValue); // 根据BitValue，设置SCK引脚的电平
}
uint8_t MySPI_R_MISO(void)
{
    return GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_7); // 读取MISO电平并返回
}
void MySPI_W_MOSI(uint8_t BitValue)
{
    GPIO_WriteBit(GPIOB, GPIO_Pin_6, (BitAction)BitValue); // 根据BitValue，设置MOSI引脚的电平，BitValue要实现非0即1的特性
}
//===========================================================
void MySPI_Init(void)
{
    GPIO_Init(GPIOF, GPIO_Pin_7, GPIO_Mode_Out_PP_High_Fast); // pf7:cv520电源引脚,拉低关闭
    nfc_nrstpd_down();                                        // 拉低NRSTPD
    /*GPIO初始化*/
    GPIO_Init(GPIOB, GPIO_Pin_4, GPIO_Mode_Out_PP_High_Slow); // 将PB4引脚初始化为推挽输出
    GPIO_Init(GPIOB, GPIO_Pin_5, GPIO_Mode_Out_PP_High_Slow); // 将PB5引脚初始化为推挽输出
    GPIO_Init(GPIOB, GPIO_Pin_6, GPIO_Mode_Out_PP_High_Slow); // 将PB6引脚初始化为推挽输出
    GPIO_Init(GPIOB, GPIO_Pin_7, GPIO_Mode_In_PU_No_IT);      // 将PB7引脚初始化为上拉输入

    /*设置默认电平*/
    MySPI_W_SS(1);  // SS默认高电平
    MySPI_W_SCK(0); // SCK默认低电平
}
void MySPI_Start(void)
{
    MySPI_W_SS(0); // 拉低SS，开始时序
}
void MySPI_Stop(void)
{
    MySPI_W_SS(1); // 拉高SS，终止时序
}
//=================================================================
uint8_t MySPI_SwapByte(uint8_t ByteSend) // 最简单的软件SPI实现，8位数据交换
{
    uint8_t i, ByteReceive = 0x00; // 定义接收的数据，并赋初值0x00，此处必须赋初值0x00，后面会用到

    for (i = 0; i < 8; i++) // 循环8次，依次交换每一位数据
    {
        /*两个!可以对数据进行两次逻辑取反，作用是把非0值统一转换为1，即：!!(0) = 0，!!(非0) = 1*/
        MySPI_W_MOSI(!!(ByteSend & (0x80 >> i))); // 使用掩码的方式取出ByteSend的指定一位数据并写入到MOSI线
        MySPI_W_SCK(1);                           // 拉高SCK，上升沿移出数据
        if (MySPI_R_MISO())
        {
            ByteReceive |= (0x80 >> i);
        } // 读取MISO数据，并存储到Byte变量
          // 当MISO为1时，置变量指定位为1，当MISO为0时，不做处理，指定位为默认的初值0
        MySPI_W_SCK(0); // 拉低SCK，下降沿移入数据
    }

    return ByteReceive; // 返回接收到的一个字节数据
}
void CV520_WriteReg(uint8_t reg, uint8_t val) // 基于MySPI_SwapByte函数的CV520寄存器写入函数
{
    MySPI_Start();                     // 拉低片选，开始通信
    MySPI_SwapByte((reg << 1) & 0x7E); /* 首字节: 写模式 + 地址 */
    MySPI_SwapByte(val);
    MySPI_Stop();
}
uint8_t CV520_ReadReg(uint8_t reg)
{
    uint8_t val;
    MySPI_Start();                              // 拉低片选，开始通信
    MySPI_SwapByte(((reg << 1) & 0x7E) | 0x80); /* 首字节: 读模式 + 地址 */
    val = MySPI_SwapByte(0xFF);                 /* dummy 字节            */
    MySPI_Stop();
    return val;
}

void cv520_readID(uint8_t *UID)
{

    *UID = CV520_ReadReg(0x37);
    // *UID = CV520_ReadReg(0xFF);	//发送读ID命令，读取ID
}
//==============================================================
// 初始化CV520芯片，返回0表示成功
uint8_t CV520_Init(void)
{
    uint8_t i;
    
    // ========== 1. 软件复位 ==========
    // 寄存器地址0x01：Commander寄存器（命令寄存器）
    // 写入0x0F：SoftReset软复位命令
    // 为什么要复位：上电/异常后寄存器状态不确定，复位后回到默认值，避免未知状态导致通信异常
    // 不复位的后果：随机值可能导致天线关闭、速率错误，完全读不到卡
    CV520_WriteReg(0x01, 0x0F);
    
    // 等待复位完成，最多等10ms
    // 复位过程中CommandReg的PowerDown位会保持1，复位完成后自动清0
    for(i = 0; i < 200; i++)
    {
        if( (CV520_ReadReg(0x01) & 0x10) == 0 ) break;
        Delay_ms(1);
    }
    if(i >= 200) return 1; // 复位超时失败

    // ========== 2. 配置定时器（做射频通信超时用，防止卡死） ==========
    // 寄存器地址0x2A：Towered寄存器（定时器模式寄存器）
    // 写入0x80：
    // - bit7 (Taut) = 1：数据发送结束后自动启动定时器，不用手动开，简化代码
    // - bit6~5 (TGated[1:0]) = 00：关闭门控模式，不用外部引脚控制定时器
    // - bit4 (TAutoRestart) = 0：定时器计数到0就停下，单次计时
    // - bit3~0 (TPrescaler_Hi[3:0]) = 0：定时器分频系数高4位设为0
    // 为什么这么设：发送命令后自动计时，卡片超时不回复就退出，避免程序死等
    // 不设的后果：没卡的时候程序会一直卡在“等回复”的死循环里
    CV520_WriteReg(0x2A, 0x80);
    
    // 寄存器地址0x2B：TPrescalerReg寄存器（分频低8位）
    // 写入0xA9：分频系数低8位，总分频值 = 0x00A9 = 169
    // 配合公式 ftimer = 13.56MHz / (2*169 + 2) ≈ 39.9kHz，每个计数约25us
    CV520_WriteReg(0x2B, 0xA9);
    
    // 寄存器地址0x2C、0x2D：TreloadReg定时器重载值（高8位+低8位）
    // 写入0x03E8 = 1000，超时时间 = 1000 * 25us = 25ms，足够卡片响应
    CV520_WriteReg(0x2C, 0x03); // 重载值高8位
    CV520_WriteReg(0x2D, 0xE8); // 重载值低8位

    // ========== 3. 开启射频天线输出 ==========
    // 寄存器地址0x14：TxControlReg（天线控制寄存器）
    // 写入0x83：
    // - bit7 (InvTx2RFOn) = 1：保持默认，TX2输出反相，保证差分天线正常驱动
    // - bit1 (Tx2RFEn) = 1：开启TX2引脚的射频驱动
    // - bit0 (Tx1RFEn) = 1：开启TX1引脚的射频驱动
    // 为什么这么设：芯片复位后天线驱动默认关闭，必须开启才能产生13.56MHz射频场
    // 卡片靠射频场供电，没开天线的话卡片完全不会响应任何命令
    // 不设的后果：天线无输出，读卡完全没反应
    CV520_WriteReg(0x14, 0x83);

    // ========== 4. 设置100% ASK调制 ==========
    // 寄存器地址0x15：Tasked寄存器（发送调制设置）
    // 写入0x40：bit6 (Force100ASK) = 1，强制100%幅度调制
    // 为什么这么设：ISO14443A标准要求100%ASK调制，兼容性最好，所有M1卡都支持
    // 不设的后果：调制深度不够，部分卡片解调失败，读卡距离近或者完全读不到
    CV520_WriteReg(0x15, 0x40);

    // ========== 5. 设置通信速率为106kbit/s ==========
    // 寄存器地址0x12：TxModeReg（发送模式寄存器）
    // 写入0x00：bit6~4 (Txbps[2:0]) = 000，发送速率106kbit/s
    // 寄存器地址0x13：Remodeler寄存器（接收模式寄存器）
    // 写入0x00：bit6~4 (Rxbps[2:0]) = 000，接收速率106kbit/s
    // 为什么这么设：寻卡、防冲突必须使用106k基础速率，这是协议强制规定
    // 不设的后果：速率不匹配，卡片回复的数据解不出来
    CV520_WriteReg(0x12, 0x00);
    CV520_WriteReg(0x13, 0x00);

    // ========== 6. 清空FIFO缓冲区 ==========
    // 寄存器地址0x0A：FIFOLevelReg（FIFO长度寄存器）
    // 写入0x80：bit7 (FlushBuffer) = 1，清空FIFO的读写指针
    // 清除复位后可能残留的垃圾数据
    CV520_WriteReg(0x0A, 0x80);
    
    return 0;
}
// 发送数据并接收应答
// txBuf：要发送的数据缓冲区
// txLen：发送字节数
// rxBuf：接收数据缓冲区（用户提供）
// 返回值：成功返回接收字节数，失败返回0
uint8_t CV520_Transceive(uint8_t *txBuf, uint8_t txLen, uint8_t *rxBuf)
{
    uint8_t i;
    uint8_t irqStat;
    uint8_t rxLen;
    
    // ========== 1. 清中断标志，方便后续判断状态 ==========
    // 寄存器地址0x04：ComIrqReg（通信中断标志寄存器）
    // 写入0x7F：清零所有中断标志位（写1清零）
    CV520_WriteReg(0x04, 0x7F);
    
    // ========== 2. 清空FIFO ==========
    CV520_WriteReg(0x0A, 0x80);
    
    // ========== 3. 把要发送的数据写入FIFO ==========
    for(i = 0; i < txLen; i++)
    {
        // 寄存器地址0x09：FIFODataReg（FIFO数据寄存器）
        // 写一次就往FIFO里塞一个字节
        CV520_WriteReg(0x09, txBuf[i]);
    }
    
    // ========== 4. 启动收发命令 ==========
    // 寄存器地址0x01：Commander寄存器
    // 写入0x0C：Transceiver命令，发送FIFO里的数据，发完自动进入接收模式
    CV520_WriteReg(0x01, 0x0C);
    
    // 寄存器地址0x0D：BitFramingReg（位帧控制寄存器）
    // bit7 (StartSend) 置1，立即开始发送数据
    // 注意：这里只置StartSend位，不改变其他位，所以先读再改
    CV520_WriteReg(0x0D, CV520_ReadReg(0x0D) | 0x80);
    
    // ========== 5. 等待接收完成/超时/错误 ==========
    // 最多循环2000次，防止极端情况卡死
    for(i = 0; i < 2000; i++)
    {
        // 读中断标志寄存器
        irqStat = CV520_ReadReg(0x04);
        
        // bit5 (Exira) = 1：接收完成，收到了有效数据
        // bit0 (Tierra) = 1：定时器超时，没收到回复
        // 满足任意一个就退出等待
        if(irqStat & 0x20 || irqStat & 0x01) break;
    }
    
    // ========== 6. 检查有没有错误 ==========
    // 寄存器地址0x06：Error寄存器（错误标志）
    // 只要有任何错误位，直接返回失败
    if( CV520_ReadReg(0x06) & 0x1F )
    {
        return 0;
    }
    
    // 超时了也返回失败
    if( !(irqStat & 0x20) )
    {
        return 0;
    }
    
    // ========== 7. 读取接收到的数据 ==========
    // 读FIFOLevelReg，看FIFO里有多少个字节
    rxLen = CV520_ReadReg(0x0A) & 0x7F;
    if(rxLen == 0) return 0;
    
    // 逐个从FIFO里读出数据
    for(i = 0; i < rxLen; i++)
    {
        rxBuf[i] = CV520_ReadReg(0x09);
    }
    
    // 停止当前命令，回到空闲态
    CV520_WriteReg(0x01, 0x00);
    
    return rxLen;
}
// 寻卡，返回0表示成功找到卡
// atqa：存放卡片返回的2字节ATQA（卡类型）
uint8_t CV520_Request(uint8_t *atqa)
{
    uint8_t txBuf[1];
    uint8_t rxLen;
    
    // REQA命令：0x26，唤醒空闲状态的卡
    txBuf[0] = 0x26;
    
    // ========== 关键设置：7位短帧 ==========
    // 寄存器地址0x0D：BitFramingReg
    // 写入0x07：TxLastBits[2:0] = 7
    // 作用：最后一个字节只发送低7位
    // 为什么这么设：ISO14443A协议规定REQA是7位短帧，不是完整8位字节
    // 不设的后果：发8位0x26，卡片认为是非法命令，完全不响应
    CV520_WriteReg(0x0D, 0x07);
    
    // 发送并接收
    rxLen = CV520_Transceive(txBuf, 1, atqa);
    
    // 正常ATQA是2字节
    if(rxLen == 2)
    {
        return 0; // 寻卡成功
    }
    
    return 1; // 寻卡失败
}
// 防冲突，获取4字节UID
// uid：存放4字节卡号的缓冲区
// 返回0表示成功
uint8_t CV520_Anticoll(uint8_t *uid)
{
    uint8_t txBuf[2];
    uint8_t rxBuf[10];
    uint8_t rxLen;
    uint8_t i;
    
    // 防冲突命令格式：SEL + NVB
    // SEL = 0x93：级联级别1，对应4字节UID
    // NVB = 0x20：有效位数为0，让所有卡返回完整UID
    txBuf[0] = 0x93;
    txBuf[1] = 0x20;
    
    // 设置为正常8位字节发送，TxLastBits=0
    CV520_WriteReg(0x0D, 0x00);
    
    // 发送并接收
    rxLen = CV520_Transceive(txBuf, 2, rxBuf);
    
    // 正常返回5字节：4字节UID + 1字节BCC校验
    if(rxLen == 5)
    {
        // 校验BCC：前4字节异或等于第5字节
        uint8_t bcc = rxBuf[0] ^ rxBuf[1] ^ rxBuf[2] ^ rxBuf[3];
        if(bcc == rxBuf[4])
        {
            // 校验通过，复制UID
            for(i = 0; i < 4; i++)
            {
                uid[i] = rxBuf[i];
            }
            return 0;
        }
    }
    
    return 1;
}
void nfc_run(void)
{
    memset(atqa, 0, sizeof(atqa)); // 清空ATQA缓冲区
    memset(uid, 0, sizeof(uid)); // 清空UID缓冲区
	// 1. 先寻卡
	if (CV520_Request(atqa) == 0)
	{
		// 2. 寻卡成功，做防冲突拿UID
		if (CV520_Anticoll(uid) == 0)
		{
			// 拿到UID了！uid[0]~uid[3]就是4字节卡号
			// 如果UID匹配，执行相应操作
			if (memcmp(uid, myuid, 4) == 0)
			{
				// UID匹配，执行操作
				open_flag = 1; // 设置开门标志
			}
			else
			{
				open_flag = 0; // 清除开门标志
			}
		}
	}
}