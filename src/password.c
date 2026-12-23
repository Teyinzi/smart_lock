/**
 ******************************************************************************
 * @file    password.c
 * @brief   密码存储与校验（EEPROM 读写）
 *
 * 【EEPROM 是什么】
 *   芯片内部有一小块"断电也不丢"的存储区，容量很小（STM8L052 只有 256 字节），
 *   专门用来存密码、校准值、设备编号这类"必须记住"的小数据。
 *   读写方式是"按地址一个一个字节"操作，非常原始，但足够可靠。
 *
 * 【为什么要一个"魔术标记"】
 *   新芯片的 EEPROM 内容全是 0xFF（或者上次烧别的程序留下的垃圾）。
 *   如果直接读出来当密码用，那就是一坨乱码，谁也开不了锁。
 *   所以我们在固定地址写一个特定值（0xA5）当"已初始化"的标记：
 *     读到 0xA5  -> 说明这片 EEPROM 是本程序初始化过的，密码可以直接用
 *     读不到      -> 说明是全新/被别人擦过，写入出厂默认密码
 ******************************************************************************
 */
#include "password.h"
#include "config.h"
#include "stm8l15x.h"

/* 出厂默认密码（首次上电时写进 EEPROM）。
   用户密码 "080501"，管理员密码 "123456"。
   正式产品里建议改成"随机生成 + 贴在电池仓里"，这里为了好记先用简单值。 */
static const uint8_t k_default_user[PWD_LEN] = {'0', '8', '0', '5', '0', '1'};
static const uint8_t k_default_admin[ADMIN_PWD_LEN] = {'1', '2', '3', '4', '5', '6'};

/* RAM 里的密码影子（每次校验都读 EEPROM 太慢，所以开机读一次存着） */
static uint8_t s_user[PWD_LEN];
static uint8_t s_admin[ADMIN_PWD_LEN];

/* ==========================================================================
 * 底层：读 / 写 一个字节
 * --------------------------------------------------------------------------
 * ★ 下面用 #ifdef MOCK_PC 分成两套：
 *   真机（Cosmic 编译）走 FLASH 库函数，真正读写 EEPROM；
 *   电脑模拟（gcc 编译）没有真 EEPROM，就用一个 RAM 数组冒充，
 *   这样你在 VSCode 里也能单步调试"改密码"的流程。
 * ========================================================================== */
#ifdef MOCK_PC

/* ---- 电脑模拟：用一块 RAM 假装 EEPROM ---- */
static uint8_t s_mock_ee[32]; /* 假装有 32 字节 EEPROM */

static uint8_t ee_read(uint16_t addr) { return s_mock_ee[addr - EE_BASE]; }

static void ee_write(uint16_t addr, uint8_t val) { s_mock_ee[addr - EE_BASE] = val; }

#else

/* ---- 真机：真正的 EEPROM ---- */

/* 读一个字节：EEPROM 是"内存映射"的，直接用指针读就行 */
static uint8_t ee_read(uint16_t addr) { return *(volatile uint8_t *)addr; }

/* 写一个字节：必须"先解锁 -> 写 -> 再上锁"，这是 STM8 的规定 */
static void ee_write(uint16_t addr, uint8_t val) {
	FLASH_Unlock(FLASH_MemType_Data);		/* 解锁数据 EEPROM */
	FLASH_ProgramByte((uint32_t)addr, val); /* 写入一个字节 */
	FLASH_Lock(FLASH_MemType_Data);			/* 立刻上锁，防止被误写 */
}

#endif /* MOCK_PC */

/**
 * @brief 从 EEPROM 读出一段密码到 RAM 影子区
 */
static void pwd_read_from_ee(uint16_t base, uint8_t *out, uint8_t len) {
	uint8_t i;
	for (i = 0; i < len; i++) {
		out[i] = ee_read((uint16_t)(base + i));
	}
}

/**
 * @brief 把一段密码写进 EEPROM，同时更新 RAM 影子
 */
static void pwd_write_to_ee(uint16_t base, const uint8_t *src, uint8_t len) {
	uint8_t i;
	for (i = 0; i < len; i++) {
		ee_write((uint16_t)(base + i), src[i]);
	}
}

/**
 * @brief 比较两段密码是否完全相同
 * @return 1=相同，0=不同
 */
static uint8_t pwd_compare(const uint8_t *a, const uint8_t *b, uint8_t len) {
	uint8_t i;
	for (i = 0; i < len; i++) {
		if (a[i] != b[i]) { return 0; }
	}
	return 1;
}

/* ============================ 对外接口 ============================ */

/**
 * @brief 开机调用：把密码准备好
 *
 * 流程：
 *   看魔术标记 -> 对不上就写默认密码 + 写标记 -> 把密码读进 RAM 影子
 */
void Pwd_Load(void) {
	if (ee_read(EE_MAGIC) != EE_MAGIC_VALUE) {
		/* 第一次上电（或者 EEPROM 被擦过）：写入出厂默认密码 */
		pwd_write_to_ee(EE_USER_PWD, k_default_user, PWD_LEN);
		pwd_write_to_ee(EE_ADMIN_PWD, k_default_admin, ADMIN_PWD_LEN);
		ee_write(EE_MAGIC, EE_MAGIC_VALUE);
	}

	/* 读进 RAM，后面校验就不用再碰 EEPROM 了 */
	pwd_read_from_ee(EE_USER_PWD, s_user, PWD_LEN);
	pwd_read_from_ee(EE_ADMIN_PWD, s_admin, ADMIN_PWD_LEN);
}

/**
 * @brief 校验用户密码
 * @param pwd 用户输入的密码（字符 '0'~'9'）
 * @param len 输入了几位
 * @return 1=正确，0=错误
 */
uint8_t Pwd_Check_User(const uint8_t *pwd, uint8_t len) {
	if (len != PWD_LEN) { return 0; /* 位数都不对，肯定错 */ }
	return pwd_compare(pwd, s_user, PWD_LEN);
}

/**
 * @brief 校验管理员密码
 */
uint8_t Pwd_Check_Admin(const uint8_t *pwd, uint8_t len) {
	if (len != ADMIN_PWD_LEN) { return 0; }
	return pwd_compare(pwd, s_admin, ADMIN_PWD_LEN);
}

/**
 * @brief 修改用户密码（写进 EEPROM，断电不丢）
 */
void Pwd_Save_User(const uint8_t *pwd) {
	pwd_write_to_ee(EE_USER_PWD, pwd, PWD_LEN);
	pwd_read_from_ee(EE_USER_PWD, s_user, PWD_LEN); /* 同步 RAM 影子 */
}

/**
 * @brief 取出当前用户密码（目前调试用，也可以用来做"密码回显"）
 */
void Pwd_Get_User(uint8_t *out) {
	uint8_t i;
	for (i = 0; i < PWD_LEN; i++) {
		out[i] = s_user[i];
	}
}
