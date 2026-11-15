/*
 * tc358749x.h TC358749XBG ALSA SoC audio codec driver
 *
 * Copyright (c) 2016 Fuzhou Rockchip Electronics Co., Ltd
 * Author: Roy <luoxiaotan@rock-chips.com>
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.*
 */

#ifndef _TC358749X_H
#define _TC358749X_H


#define TC358749X_CHIP_ID		0x0000
#define TC358749X_CHIP_ID_VAL	0x0147

#define TC358749X_SYS_CTL		0x0002
#define TC358749X_Conf_CTL	0x0004

#define TC358749X_INT_STATUS	0x0014
#define HDMI_RX_INT_STATUS     (0x01<<9)

#define TC358749X_INT_MASK	0x0016
#define TC358749X_INT_FLAG	0x0018

#define TC358749X_FORCE_MUTE		0x8600
#define MUTE				0x1
#define FORCE_DMUTE_MASK		BIT(0)
#define FORCE_AMUTE_MASK		BIT(4)

#define TC358749X_FS_IMODE              0x8620
#define TC358749X_FS_SET		      0x8621
#define FS_SET_MASK	         0xf
#define FS_44100			0x0
#define FS_48000			0x2
#define FS_32000			0x3
#define FS_22050			0x4
#define FS_24000			0x6
#define FS_88200			0x8
#define FS_96000			0xa
#define FS_176400			0xc
#define FS_192000			0xe


#define CBIT_INTERRUPT_STATUS  0x8505
#define I_CBIT_FS_MASK                    (0x1<<1)

#define MISC_INTERRUPT_STATUS  0x850b
#define I_SYNC_CHG_MASK        (0x01<<1)

#define CBIT_INTERRUPT_MASK          0x8515
#define M_CBIT_FS_MASK                   (0x1<<1)
#define M_CBIT_FS_MASK_ON           (0x1<<1)
#define M_CBIT_FS_MASK_OFF          (0x0<<1)

#define MISC_INTERRUPT_MASK    0x851B
#define M_SYNC_CHG_MASK            (0x1<<1)
#define M_SYNC_CHG_MASK_ON     (0x1<<1)
#define M_SYNC_CHG_MASK_OFF    (0x0<<1)

#define TC358749X_RX_STATUS		0x8520
#define TC358749X_VI_STATUS		0x8521
#define TC358749X_VI_STATUS1	         0x8522
#define TC358749X_AU_STATUS0	         0x8523
#define TC358749X_AU_STATUS1     	0x8524
#define TC358749X_VI_STATUS2	         0x8525
#define TC358749X_CLK_STATUS	         0x8526
#define TC358749X_PHYERR_STATUS	0x8527
#define TC358749X_VI_STATUS3	         0x8528

#define TC358749X_SDO_MODE0		0x8651
#define TC358749X_SDO_MODE1		0x8652

struct tc358749x_priv {
	struct regmap			*regmap;
	struct regmap			*regmap_double;
	struct i2c_client		*client;
	struct device			*dev;

	struct delayed_work work;
	struct workqueue_struct *workqueue;

	struct gpio_desc		*gpio_power;
	struct gpio_desc		*gpio_power18;
	struct gpio_desc		*gpio_power33;
	struct gpio_desc		*gpio_csi_ctl;
	struct gpio_desc		*gpio_reset;
	struct gpio_desc		*gpio_stanby;
	struct gpio_desc		*gpio_int;
        int                                          irq;
        uint8_t                                  changed;
        uint8_t data[4];
};

#endif
