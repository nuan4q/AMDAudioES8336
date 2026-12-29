//
//  AMDAudioRegs.hpp
//  AMDAudioES8336
//
//  Hardware register definitions verified against upstream Linux kernel:
//   - sound/soc/amd/renoir/rn_chip_offset_byte.h
//   - sound/soc/amd/acp/amd.h, acp-i2s.c, acp-legacy-common.c, acp-platform.c
//   - sound/soc/codecs/es8316.h, es8316.c
//   - include/linux/designware_i2c.h
//   - drivers/pinctrl/pinctrl-amd.h
//   - drivers/clk/x86/clk-fch.c
//

#ifndef AMDAudioRegs_hpp
#define AMDAudioRegs_hpp

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>

#define AMDAUDIO_VERSION "2.1.1"
#define AMDAUDIO_LOG(fmt, ...) IOLog("AMDAudioES8336: " fmt "\n", ##__VA_ARGS__)

#ifndef BIT
#define BIT(n) (1UL << (n))
#endif

#define cpu_relax() asm volatile("rep; nop")

// ============================================================================
// AMD ACP3x Renoir / Lucienne (PCI 1022:15E2 rev 0x01, BAR0 = 256 KB)
// ============================================================================
#define ACP_PHY_BASE_ADDRESS                    0x1240000

// ATU (AXI-to-AXI Address Translation Unit)
#define ACP_AXI2AXI_ATU_PAGE_SIZE_GRP_1         0x1240C00
#define ACP_AXI2AXI_ATU_BASE_ADDR_GRP_1         0x1240C04
#define ACP_AXI2AXI_ATU_PAGE_SIZE_GRP_2         0x1240C08
#define ACP_AXI2AXI_ATU_BASE_ADDR_GRP_2         0x1240C0C
#define ACP_AXI2AXI_ATU_PAGE_SIZE_GRP_5         0x1240C20
#define ACP_AXI2AXI_ATU_BASE_ADDR_GRP_5         0x1240C24
#define ACP_AXI2AXI_ATU_CTRL                    0x1240C40

#define ACP_ATU_GRP1_OFFSET                     0x0
#define ACP_ATU_GRP2_OFFSET                     0x4000
#define ACP_PAGE_SIZE_4K_ENABLE                 0x2

// Clock / Reset / Power
#define ACP_SOFT_RESET                          0x1241000
#define ACP_CONTROL                             0x1241004
#define ACP_STATUS                              0x1241008
#define ACP_I2S_PIN_CONFIG                      0x1241400
#define ACP_PGFSM_CONTROL                       0x124141C
#define ACP_PGFSM_STATUS                        0x1241420
#define ACP_CLKMUX_SEL                          0x1241424

// External Interrupts (rn_rsrc: irq_reg_offset = 0x1800, offset = 20, irqp_used = 0)
#define ACP_EXTERNAL_INTR_ENB                   0x1241800
#define ACP_EXTERNAL_INTR_CNTL                  0x1241804
#define ACP_EXTERNAL_INTR_STAT                  0x1241808
#define ACP_ERROR_STATUS                        0x12418C4

#define ACP_EXT_INTR_STAT_CLEAR_MASK            0xFFFFFFFFU
#define ACP_ERROR_MASK                          0x20000000U
#define ACP_PDM_DMA_STAT_BIT                    16
#define ACP_PDM_DMA_INTR_MASK                   BIT(16)
// rn_rsrc.offset = 20, I2S_TX_THRESHOLD(20) = 20 + 8 = 28
#define ACP_I2S_SP_TX_STAT_BIT                  28
#define ACP_I2S_SP_TX_INTR_MASK                 BIT(28)

// Power & Reset Masks
#define ACP_PGFSM_CNTL_POWER_OFF_MASK           0x0U
#define ACP_PGFSM_CNTL_POWER_ON_MASK            0x1U
#define ACP_PGFSM_STATUS_MASK                   0x3U
#define ACP_POWERED_ON                          0x0U
#define ACP_POWER_ON_IN_PROGRESS                0x1U
#define ACP_POWERED_OFF                         0x2U
#define ACP_SOFT_RESET_DONE_MASK                0x10001U

// SRAM / Scratch PTE layout (matches Linux rn_rsrc exactly!)
// scratch_reg_offset = 0x12800 (0x1240000 + 0x12800 = 0x1252800)
// sram_pte_offset    = 0x02052800
#define ACP_SCRATCH_REG_BASE                    0x1252800
#define ACP_SRAM_PTE_OFFSET                     0x02052800U

#define ACP_SRAM_SP_PB_PTE_OFFSET               0x000U   // Pages 0..31 (0x000..0x0FF)
#define ACP_SRAM_PDM_PTE_OFFSET                 0x400U   // Pages 128..159 (0x400..0x4FF)
#define ACP_SP_PB_FIFO_ADDR_OFFSET              0x500U   // FIFO in SRAM: 0x02052D00

#define ACP_REGION2_OFFSET                      0x02000000U
#define ACP_I2S_SP_TX_MEM_WINDOW_START          (0x04000000U + ACP_REGION2_OFFSET) // 0x06000000
#define ACP_PDM_MEM_WINDOW_START                (0x04080000U + ACP_REGION2_OFFSET) // 0x06080000

#define ACP_DMA_PAGE_SIZE                       4096U
#define ACP_I2S_FIFO_SIZE                       0x100U
#define ACP_I2S_DMA_SIZE                        0x40U
#define ACP_COUNTER                             20000U

// ACP_AUDIO_BUFFERS - I2S_SP TX (Playback)
#define ACP_I2S_TX_RINGBUFADDR                  0x1242024
#define ACP_I2S_TX_RINGBUFSIZE                  0x1242028
#define ACP_I2S_TX_LINKPOSITIONCNTR             0x124202C
#define ACP_I2S_TX_FIFOADDR                     0x1242030
#define ACP_I2S_TX_FIFOSIZE                     0x1242034
#define ACP_I2S_TX_DMA_SIZE                     0x1242038
#define ACP_I2S_TX_LINEARPOSITIONCNTR_HIGH      0x124203C
#define ACP_I2S_TX_LINEARPOSITIONCNTR_LOW       0x1242040
#define ACP_I2S_TX_INTR_WATERMARK_SIZE          0x1242044

// ACP_I2S_TDM - I2S_SP Control
#define ACP_I2STDM_IER                          0x1242400
#define ACP_I2STDM_IRER                         0x1242404
#define ACP_I2STDM_RXFRMT                       0x1242408
#define ACP_I2STDM_ITER                         0x124240C
#define ACP_I2STDM_TXFRMT                       0x1242410
#define ACP_I2STDM_ITER_SAMP_LEN_MASK           0x38U
#define ACP_I2STDM_XFER_RES_16BIT               0x02U
#define ACP_I2STDM_XFER_RES_24BIT               0x04U
#define ACP_I2STDM_XFER_RES_32BIT               0x05U

// ACP_WOV_PDM - Digital Microphone Capture
#define ACP_WOV_PDM_ENABLE                      0x1242C04
#define ACP_WOV_PDM_DMA_ENABLE                  0x1242C08
#define ACP_WOV_RX_RINGBUFADDR                  0x1242C0C
#define ACP_WOV_RX_RINGBUFSIZE                  0x1242C10
#define ACP_WOV_RX_LINKPOSITIONCNTR             0x1242C14
#define ACP_WOV_RX_LINEARPOSITIONCNTR_HIGH      0x1242C18
#define ACP_WOV_RX_LINEARPOSITIONCNTR_LOW       0x1242C1C
#define ACP_WOV_RX_INTR_WATERMARK_SIZE          0x1242C20
#define ACP_WOV_PDM_FIFO_FLUSH                  0x1242C24
#define ACP_WOV_PDM_NO_OF_CHANNELS              0x1242C28
#define ACP_WOV_PDM_DECIMATION_FACTOR           0x1242C2C
#define ACP_WOV_MISC_CTRL                       0x1242C5C
#define ACP_WOV_CLK_CTRL                        0x1242C60

#define ACP_PDM_DMA_EN_STATUS                   0x2U
#define ACP_WOV_GAIN_CONTROL                    0x18U
#define ACP_WOV_GAIN_CONTROL_SHIFT              0x3U

// ============================================================================
// Synopsys DesignWare I2C Controller (I2CD: AMDI0010, _UID=3, MMIO 0xFEDC5000)
// ============================================================================
#define AMD_I2CD_PHYS_ADDR                      0xFEDC5000ULL
#define AMD_I2CD_MMIO_SIZE                      0x1000ULL

#define DW_IC_CON                               0x00
#define DW_IC_TAR                               0x04
#define DW_IC_DATA_CMD                          0x10
#define DW_IC_SS_SCL_HCNT                       0x14
#define DW_IC_SS_SCL_LCNT                       0x18
#define DW_IC_FS_SCL_HCNT                       0x1C
#define DW_IC_FS_SCL_LCNT                       0x20
#define DW_IC_INTR_STAT                         0x2C
#define DW_IC_INTR_MASK                         0x30
#define DW_IC_RAW_INTR_STAT                     0x34
#define DW_IC_CLR_INTR                          0x40
#define DW_IC_CLR_TX_ABRT                       0x54
#define DW_IC_CLR_STOP_DET                      0x60
#define DW_IC_ENABLE                            0x6C
#define DW_IC_STATUS                            0x70
#define DW_IC_TXFLR                             0x74
#define DW_IC_RXFLR                             0x78
#define DW_IC_SDA_HOLD                          0x7C
#define DW_IC_TX_ABRT_SOURCE                    0x80
#define DW_IC_ENABLE_STATUS                     0x9C
#define DW_IC_COMP_TYPE                         0xFC

#define DW_IC_COMP_TYPE_VALUE                   0x44570140U
#define DW_IC_CON_MASTER                        BIT(0)
#define DW_IC_CON_SPEED_STD                     (1U << 1)
#define DW_IC_CON_SPEED_FAST                    (2U << 1)
#define DW_IC_CON_RESTART_EN                    BIT(5)
#define DW_IC_CON_SLAVE_DISABLE                 BIT(6)

#define DW_IC_DATA_CMD_READ                     BIT(8)
#define DW_IC_DATA_CMD_STOP                     BIT(9)
#define DW_IC_DATA_CMD_RESTART                  BIT(10)

#define DW_IC_STATUS_ACTIVITY                   BIT(0)
#define DW_IC_STATUS_TFNF                       BIT(1)
#define DW_IC_STATUS_TFE                        BIT(2)
#define DW_IC_STATUS_RFNE                       BIT(3)
#define DW_IC_STATUS_MST_ACTIVITY               BIT(5)

#define DW_IC_INTR_TX_ABRT                      BIT(6)
#define DW_IC_INTR_STOP_DET                     BIT(9)

// ============================================================================
// AMD Kerncz GPIO Controller (AMDI0030, MMIO 0xFED81500, size 0x400)
// ============================================================================
#define AMD_GPIO_PHYS_ADDR                      0xFED81500ULL
#define AMD_GPIO_MMIO_SIZE                      0x400ULL

#define AMD_GPIO_PIN_STS_BIT                    BIT(16)
#define AMD_GPIO_PULL_UP_EN_BIT                 BIT(20)
#define AMD_GPIO_PULL_DOWN_EN_BIT               BIT(21)
#define AMD_GPIO_OUTPUT_VALUE_BIT               BIT(22)
#define AMD_GPIO_OUTPUT_ENABLE_BIT              BIT(23)

// AMD FCH MISC Clock Control (OSCOUT1 48 MHz MCLK)
#define AMD_FCH_MISC_PHYS_ADDR                  0xFED80E00ULL
#define AMD_FCH_MISC_MMIO_SIZE                  0x100ULL
#define AMD_FCH_MISCCLKCNTL1                    0x40
#define AMD_FCH_OSCCLKENB_BIT                   BIT(2)

// ============================================================================
// Everest Semiconductor ES8336 / ES8316 Codec Registers (es8316.h)
// ============================================================================
#define ES8316_RESET                            0x00
#define ES8316_CLKMGR_CLKSW                     0x01
#define ES8316_CLKMGR_CLKSEL                    0x02
#define ES8316_CLKMGR_ADCOSR                    0x03
#define ES8316_CLKMGR_ADCDIV1                   0x04
#define ES8316_CLKMGR_ADCDIV2                   0x05
#define ES8316_CLKMGR_DACDIV1                   0x06
#define ES8316_CLKMGR_DACDIV2                   0x07
#define ES8316_CLKMGR_CPDIV                     0x08

#define ES8316_SERDATA1                         0x09
#define ES8316_SERDATA_ADC                      0x0A
#define ES8316_SERDATA_DAC                      0x0B

#define ES8316_SYS_VMIDSEL                      0x0C
#define ES8316_SYS_PDN                          0x0D
#define ES8316_SYS_LP1                          0x0E
#define ES8316_SYS_LP2                          0x0F
#define ES8316_SYS_VMIDLOW                      0x10
#define ES8316_SYS_VSEL                         0x11
#define ES8316_SYS_REF                          0x12

#define ES8316_HPMIX_SEL                        0x13
#define ES8316_HPMIX_SWITCH                     0x14
#define ES8316_HPMIX_PDN                        0x15
#define ES8316_HPMIX_VOL                        0x16

#define ES8316_CPHP_OUTEN                       0x17
#define ES8316_CPHP_ICAL_VOL                    0x18
#define ES8316_CPHP_PDN1                        0x19
#define ES8316_CPHP_PDN2                        0x1A
#define ES8316_CPHP_LDOCTL                      0x1B

#define ES8316_DAC_PDN                          0x2F
#define ES8316_DAC_SET1                         0x30
#define ES8316_DAC_SET2                         0x31
#define ES8316_DAC_SET3                         0x32
#define ES8316_DAC_VOLL                         0x33
#define ES8316_DAC_VOLR                         0x34

#define ES8316_GPIO_SEL                         0x4D
#define ES8316_GPIO_DEBOUNCE                    0x4E
#define ES8316_GPIO_FLAG                        0x4F

// ES8316 / ES8336 bit fields
#define ES8316_RESET_CSM_ON                     0x80
#define ES8316_CLKMGR_CLKSW_MCLK_DIV            0x80
#define ES8316_CLKMGR_CLKSW_MCLK_ON             0x40
#define ES8316_CLKMGR_CLKSW_BCLK_ON             0x20
#define ES8316_CLKMGR_CLKSW_CP_CLK_ON           0x10
#define ES8316_CLKMGR_CLKSW_ADC_CLK_ON          0x08
#define ES8316_CLKMGR_CLKSW_DAC_CLK_ON          0x04

#define ES8316_SERDATA1_MASTER                  0x80
#define ES8316_SERDATA2_FMT_I2S                 0x00
#define ES8316_SERDATA2_LEN_24                  0x00
#define ES8316_SERDATA2_LEN_16                  0x0C
#define ES8316_SERDATA2_LEN_32                  0x10

#define ES8316_DAC_SET1_MUTE                    0x20
#define ES8316_DAC_SET1_SOFT_RAMP_DISABLE       0x10

#define ES8316_GPIO_FLAG_GM_NOT_SHORTED         0x02
#define ES8316_GPIO_FLAG_HP_NOT_INSERTED        0x04

#endif /* AMDAudioRegs_hpp */
