/*
 * tc358749x.c TC358749XBG ALSA SoC audio codec driver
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
 *
 */

#include <linux/module.h>
#include <linux/delay.h>
#include <linux/irq.h>
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/init.h>
#include <linux/i2c.h>
#include <linux/of_gpio.h>
#include <linux/regmap.h>
#include <sound/soc.h>
#include <linux/skbuff.h>
#include <net/sock.h>
#include <linux/netlink.h>

#include "tc358749x.h"

#define MAX_DATA_SEND  0x01
#define NETLINK_HDMIIN 31

unsigned int tc358749_debug = 0;
module_param(tc358749_debug, int, S_IRUGO|S_IWUSR);

struct sock *nl_sk = NULL;
int pid;
uint8_t nl_start=0;
struct mutex start_mutex;             /* for start state to send changed info to user or not*/

#define tc358749_trace(level, msg, ...) \
	do { \
		if (tc358749_debug >= level) \
			printk("%s(%d): " msg , \
			__FUNCTION__, __LINE__, ## __VA_ARGS__); \
	} while (0)

static int snd_tc358749x_dai_hw_params(struct snd_pcm_substream *substream,
				       struct snd_pcm_hw_params *params,
				       struct snd_soc_dai *codec_dai)
{
	struct snd_soc_component *component = codec_dai->component;
	unsigned int fs;

	switch (params_rate(params)) {
	case 32000:
		fs = FS_32000;
		break;
	case 44100:
		fs = FS_44100;
		break;
	case 48000:
		fs = FS_48000;
		break;
	case 88200:
		fs = FS_88200;
		break;
	case 96000:
		fs = FS_96000;
		break;
	case 176400:
		fs = FS_176400;
		break;
	case 192000:
		fs = FS_192000;
		break;
	default:
		dev_err(component->dev, "Enter:%s, %d, Error rate=%d\n",
			__func__, __LINE__, params_rate(params));
		return -EINVAL;
	}
	snd_soc_component_update_bits(component, TC358749X_FS_SET, FS_SET_MASK,
				      fs);
	return 0;
}

static int snd_tc358749x_mute(struct snd_soc_dai *dai, int mute, int stream)
{
	struct snd_soc_component *component = dai->component;

	if (mute)
		snd_soc_component_update_bits(component, TC358749X_FORCE_MUTE,
					      FORCE_DMUTE_MASK, MUTE);
	else
		snd_soc_component_update_bits(component, TC358749X_FORCE_MUTE,
					      FORCE_DMUTE_MASK, !MUTE);

	return 0;
}

static const struct snd_soc_dai_ops tc358749x_dai_ops = {
	.hw_params = snd_tc358749x_dai_hw_params,
	.mute_stream = snd_tc358749x_mute,
};

static struct snd_soc_dai_driver tc358749x_dai = {
	.name = "tc358749x-audio",
	.playback = {
		.stream_name = "Playback",
		.channels_min = 2,
		.channels_max = 8,
		.rates = SNDRV_PCM_RATE_32000 |
			 SNDRV_PCM_RATE_44100 | SNDRV_PCM_RATE_48000 |
			 SNDRV_PCM_RATE_88200 | SNDRV_PCM_RATE_96000 |
			 SNDRV_PCM_RATE_176400 | SNDRV_PCM_RATE_192000,
		.formats = SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE,
	},

	.capture = {
		.stream_name = "Capture",
		.channels_min = 2,
		.channels_max = 8,
		.rates = SNDRV_PCM_RATE_32000 |
			 SNDRV_PCM_RATE_44100 | SNDRV_PCM_RATE_48000 |
			 SNDRV_PCM_RATE_88200 | SNDRV_PCM_RATE_96000 |
			 SNDRV_PCM_RATE_176400 | SNDRV_PCM_RATE_192000,
		.formats = SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE,
	},
	.ops = &tc358749x_dai_ops,
};

static int tc358749x_probe(struct snd_soc_component *component)
{
	snd_soc_component_update_bits(component, TC358749X_FORCE_MUTE,
				      FORCE_DMUTE_MASK, MUTE);
	return 0;
}

static int tc358749_set_bias_level(struct snd_soc_component *component,
				   enum snd_soc_bias_level level)
{
	switch (level) {
	case SND_SOC_BIAS_ON:
		break;

	case SND_SOC_BIAS_PREPARE:
		snd_soc_component_update_bits(component, TC358749X_FORCE_MUTE,
					      FORCE_DMUTE_MASK, !MUTE);
		break;

	case SND_SOC_BIAS_STANDBY:
		break;

	case SND_SOC_BIAS_OFF:
		snd_soc_component_update_bits(component, TC358749X_FORCE_MUTE,
					      FORCE_DMUTE_MASK, MUTE);
		break;
	}

	return 0;
}

static const struct snd_soc_component_driver soc_codec_dev_tc358749x = {
	.name = "tc358749x",
	.probe = tc358749x_probe,
	.set_bias_level = tc358749_set_bias_level,
};

static bool tc358749x_readable_register(struct device *dev, unsigned int reg)
{
	switch (reg) {
	case TC358749X_FORCE_MUTE:
         case TC358749X_FS_IMODE:
	case TC358749X_FS_SET:
	case TC358749X_SDO_MODE0:
	case TC358749X_SDO_MODE1:
	case TC358749X_RX_STATUS:
	case TC358749X_VI_STATUS:
	case TC358749X_VI_STATUS1:
	case TC358749X_AU_STATUS0:
	case TC358749X_AU_STATUS1:
	case TC358749X_VI_STATUS2:
	case TC358749X_CLK_STATUS:
	case TC358749X_PHYERR_STATUS:
	case TC358749X_VI_STATUS3:
         case CBIT_INTERRUPT_MASK:
         case MISC_INTERRUPT_MASK:
         case CBIT_INTERRUPT_STATUS:
         case MISC_INTERRUPT_STATUS:
		return true;
	default:
		return false;
	}
}
#if 0
static bool tc358749x_readable_ctl_register(struct device *dev, unsigned int reg)
{
	switch (reg) {
	case TC358749X_CHIP_ID:
	case TC358749X_SYS_CTL:
	case TC358749X_Conf_CTL:
	case TC358749X_INT_STATUS:
	case TC358749X_INT_MASK:
	case TC358749X_INT_FLAG:
		return true;
	default:
		return false;
	}
}
#endif
static bool tc358749x_volatile_register(struct device *dev,  unsigned int reg)
{
	switch (reg) {
         case CBIT_INTERRUPT_STATUS:
         case MISC_INTERRUPT_STATUS:
         case CBIT_INTERRUPT_MASK:
         case MISC_INTERRUPT_MASK:
         case TC358749X_RX_STATUS:
         case TC358749X_VI_STATUS:
         case TC358749X_VI_STATUS1:
         case TC358749X_AU_STATUS0:
         case TC358749X_AU_STATUS1:
         case TC358749X_VI_STATUS2:
         case TC358749X_CLK_STATUS:
         case TC358749X_PHYERR_STATUS:
         case TC358749X_VI_STATUS3:
         case TC358749X_FORCE_MUTE:
         case TC358749X_FS_IMODE:
         case TC358749X_FS_SET:
         case TC358749X_SDO_MODE0:
         case TC358749X_SDO_MODE1:
		return true;
	default:
		return false;
	}

}

static const struct reg_default tc358749x_reg_defaults[] = {
         {CBIT_INTERRUPT_STATUS, 0x00},
         {MISC_INTERRUPT_STATUS, 0x00},
         {CBIT_INTERRUPT_MASK, 0xff},
         {MISC_INTERRUPT_MASK, 0xff},
	{ TC358749X_RX_STATUS, 0x00 },
	{ TC358749X_VI_STATUS, 0x00 },
	{ TC358749X_VI_STATUS1, 0x00 },
	{ TC358749X_AU_STATUS0, 0x00 },
	{ TC358749X_AU_STATUS1, 0x00 },
	{ TC358749X_VI_STATUS2, 0x00 },
	{ TC358749X_CLK_STATUS, 0x00 },
	{ TC358749X_PHYERR_STATUS, 0x00 },
	{ TC358749X_VI_STATUS3, 0x00 },
         { TC358749X_FORCE_MUTE, 0xb1 },
         { TC358749X_FS_IMODE, 0xff },
	{ TC358749X_FS_SET, 0x00 },
	{ TC358749X_SDO_MODE0, 0x02 },
	{ TC358749X_SDO_MODE1, 0x60 },
};

const struct regmap_config tc358749x_regmap_config = {
	.name = "tc358749x",
	.reg_bits	= 16,
	.val_bits	= 8,
	.max_register	= TC358749X_SDO_MODE1,
	.cache_type	= REGCACHE_RBTREE,
	.reg_defaults = tc358749x_reg_defaults,
	.num_reg_defaults = ARRAY_SIZE(tc358749x_reg_defaults),
	.readable_reg = tc358749x_readable_register,
	.volatile_reg = tc358749x_volatile_register,
};

static const struct regmap_range tc358749x_ctl_ranges[] = {
	{ .range_min = TC358749X_CHIP_ID, .range_max = TC358749X_INT_FLAG },
};

static const struct regmap_access_table tc358749x_ctl_reg_table = {
	.yes_ranges = tc358749x_ctl_ranges,
	.n_yes_ranges = ARRAY_SIZE(tc358749x_ctl_ranges),
};

static const struct regmap_config tc358749x_ctl_regmap_config = {
	.name = "tc358749x-ctl",
	.reg_stride=2,
	.reg_bits = 16,
	.val_bits = 16,
	.cache_type = REGCACHE_RBTREE,
	.volatile_table = &tc358749x_ctl_reg_table,
	.rd_table = &tc358749x_ctl_reg_table,
	.max_register	= TC358749X_INT_FLAG,
};

static const struct i2c_device_id tc358749x_i2c_id[] = {
	{ "tc358749x", 0 },
	{ }
};

MODULE_DEVICE_TABLE(i2c, tc358749x_i2c_id);

static int tc358749x_parse_dts(struct i2c_client *i2c,
			       struct tc358749x_priv *tc358749x)
{
	int ret = 0;
	struct device *dev = &i2c->dev;

	tc358749x->gpio_power18 = devm_gpiod_get_optional(dev, "power18",
							GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_power18)) {
		ret = PTR_ERR(tc358749x->gpio_power18);
		dev_err(&i2c->dev, "Unable to claim gpio \"power18\".\n");
		return ret;
	}

	tc358749x->gpio_power = devm_gpiod_get_optional(dev, "power",
							GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_power)) {
		ret = PTR_ERR(tc358749x->gpio_power);
		dev_err(&i2c->dev, "Unable to claim gpio \"power\".\n");
		return ret;
	}

	tc358749x->gpio_power33 = devm_gpiod_get_optional(dev, "power33",
							GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_power33)) {
		ret = PTR_ERR(tc358749x->gpio_power33);
		dev_err(&i2c->dev, "Unable to claim gpio \"power33\".\n");
		return ret;
	}

	tc358749x->gpio_int = devm_gpiod_get_optional(dev, "int",
							GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_int)) {
		ret = PTR_ERR(tc358749x->gpio_int);
		dev_err(&i2c->dev, "Unable to claim gpio \"int\".\n");
		return ret;
	}

	tc358749x->gpio_reset = devm_gpiod_get_optional(dev, "reset",
							GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_reset)) {
		ret = PTR_ERR(tc358749x->gpio_reset);
		dev_err(&i2c->dev, "Unable to claim gpio \"reset\".\n");
		return ret;
	}

	tc358749x->gpio_csi_ctl = devm_gpiod_get_optional(dev, "csi-ctl",
							  GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_csi_ctl)) {
		ret = PTR_ERR(tc358749x->gpio_csi_ctl);
		dev_err(&i2c->dev, "Unable to claim gpio \"csi-ctl\".\n");
		return ret;
	}

	tc358749x->gpio_stanby = devm_gpiod_get_optional(dev, "stanby",
							 GPIOD_OUT_LOW);
	if (IS_ERR(tc358749x->gpio_stanby)) {
		ret = PTR_ERR(tc358749x->gpio_stanby);
		dev_err(&i2c->dev, "Unable to claim gpio \"stanby\".\n");
		return ret;
	}

	gpiod_direction_output(tc358749x->gpio_power18, 1);
        usleep_range(10, 11);
	gpiod_direction_output(tc358749x->gpio_power33, 1);
        usleep_range(10, 11);
	gpiod_direction_output(tc358749x->gpio_power, 1);
        usleep_range(10, 11);
	gpiod_direction_output(tc358749x->gpio_stanby, 1);
        usleep_range(1000, 1100);
	gpiod_direction_output(tc358749x->gpio_reset, 1);

	/* Wait 10ms tc358749x lock I2C Slave address */
	usleep_range(10000, 11000);
	/* after I2C address has been lock and set it input */
	gpiod_direction_input(tc358749x->gpio_int);
#if 0
	tc358749x->gpio_int = devm_gpiod_get_optional(dev, "int",
							GPIOD_IN);
	if (IS_ERR(tc358749x->gpio_int)) {
		ret = PTR_ERR(tc358749x->gpio_int);
		dev_err(&i2c->dev, "Unable to claim gpio \"int\".\n");
		return ret;
	}
  #endif
	return 0;
}

static int tc_netlink_send_msg(int pid, uint8_t *data, size_t size)
{
	struct sk_buff *skb = NULL;
	struct nlmsghdr *nlh = NULL;
         unsigned int len = 0;
	int ret = -1;

	if (nl_sk == NULL) {
		printk(KERN_ERR"nl_sk was not initialized\n");
		goto nlmsg_failure;
	}

	skb = alloc_skb(NLMSG_SPACE(size), GFP_ATOMIC);
	if (skb == NULL) {
		printk(KERN_ERR"failed to allocate memory\n");
		goto nlmsg_failure;
	}

	nlh = nlmsg_put(skb, 0, 0, 0, size, 0);
	if (nlh == NULL) {
		printk(KERN_ERR"failed to build nlmsg, skb_tailroom:%d, nlmsg_total_size:%d\n",
		skb_tailroom(skb), nlmsg_total_size(size));
		dev_kfree_skb(skb);
		goto nlmsg_failure;
	}
         NETLINK_CB(skb).portid = 0; //from kernel
	NETLINK_CB(skb).dst_group = 0;
	memcpy(nlmsg_data(nlh), data, size);
         len = skb->len;
	/* netlink_unicast() takes ownership of the skb and frees it itself. */
	ret = netlink_unicast(nl_sk, skb, pid, 0);
	if(ret != len){
	    printk(KERN_ERR"netlink_unicast()failed: pid=%d, ret=%d\n", pid, ret);
         }else{
	    tc358749_trace(2, "netlink_unicast() success: pid=%d, ret=%d, len=%d\n", pid, ret, len);
	}
nlmsg_failure:
	return ret;
}

static void tc_netlink_recv(struct sk_buff *skb)
{
         struct sk_buff *skb_data;
	struct nlmsghdr *nlh;
         unsigned int skb_len;
         int size;
	char str[100];

    tc358749_trace(2, "netlink_recv called\n");
	skb_data = skb_get(skb);
	while(skb_data->len>=NLMSG_SPACE(0)){
	   nlh = nlmsg_hdr(skb_data);
	   skb_len = NLMSG_ALIGN(nlh->nlmsg_len);
       size = (skb_len - NLMSG_HDRLEN);
	   memcpy(str, NLMSG_DATA(nlh), size);
#if 0
	   printk(KERN_ERR"message received: len:  %d, data_len: %d, hdr_len: %d, skb_len: %d, hdr: %d, msg: %s\n",
                                     skb_data->len, skb_data->data_len, skb_data->hdr_len, skb_len, NLMSG_HDRLEN, (char *)NLMSG_DATA(nlh));
#endif
	   pid=nlh->nlmsg_pid;
	   skb_pull(skb_data, skb_len);
        if(tc358749_debug >= 4){
	        tc_netlink_send_msg(pid, "hello world", sizeof("hello world"));
        }
    }

    if(size > 0){
       mutex_lock(&start_mutex);
       nl_start = str[0];
       mutex_unlock(&start_mutex);
       tc358749_trace(2, "message received: len:  %d, data_len: %d, hdr_len: %d, skb_len: %d, hdr: %d, size: %d, str: %s, nl_start: %d\n",
                             skb_data->len, skb_data->data_len, skb_data->hdr_len,skb_len,  NLMSG_HDRLEN, size, str, nl_start);
    }
    kfree_skb(skb_data);
}

static int tc_netlink_init(void)
{
	struct netlink_kernel_cfg cfg = {
		.input	= tc_netlink_recv,
	};

	nl_sk = netlink_kernel_create(&init_net, NETLINK_HDMIIN, &cfg);
	if (nl_sk == NULL) {
		printk(KERN_ERR"@@@@%s(%d): nl_sk is not ready\n", __FUNCTION__, __LINE__);
		return -1;
	}

	return 0;
}

static void tc_netlink_deinit(void)
{
	if (nl_sk) {
		netlink_kernel_release(nl_sk);
		nl_sk = NULL;
	}
}

static void tc358749_hpd_event(struct work_struct *p_work)
{
	struct tc358749x_priv *handle = container_of(p_work, struct tc358749x_priv, work.work);
	uint8_t temp = handle->data[0];

	mutex_lock(&start_mutex);
	if(nl_start){
		  mutex_unlock(&start_mutex);
		  tc_netlink_send_msg(pid, handle->data, MAX_DATA_SEND);
          handle->data[0] &= (~temp);
	}else{
		 mutex_unlock(&start_mutex);
	}

}
static void init_tc358749_hpd_work(struct tc358749x_priv *tc)
{
	tc->workqueue = create_workqueue("tc358749_hpd_queue");
	INIT_DELAYED_WORK(&tc->work, tc358749_hpd_event);
}
static irqreturn_t hdmiin_monitor_irq(int irq, void *dev_id)
{
        int ret;
        struct tc358749x_priv *tc = dev_id;
        unsigned int val, temp;
        uint8_t data[MAX_DATA_SEND]={0x00};

       tc358749_trace(2,  "hdmiin_monitor_irq  generator\n");

        /*check audio fs changed or not*/
        ret = regmap_read(tc->regmap, CBIT_INTERRUPT_STATUS, &val);
        if(ret){
            printk(KERN_ERR"@@@@read reg: 0x%04x failed\n", CBIT_INTERRUPT_STATUS);
            goto done;
        }
//        printk(KERN_ERR"read CBIT_INTERRUPT_STATUS: 0x%04x\n", val);
        if(val & I_CBIT_FS_MASK){
            temp = 0xff;
            ret = regmap_write(tc->regmap, CBIT_INTERRUPT_STATUS, temp);
            if(ret){
                printk(KERN_ERR"@@@@write reg: 0x%04x failed\n", CBIT_INTERRUPT_STATUS);
                goto done;
            }
            data[0]|=0x01;
            tc358749_trace(3,  "audio fs changed, clr fs interrupt status......0x%02x........\n", data[0]);
        }

        /*check video sync status changed or not*/
        ret = regmap_read(tc->regmap, MISC_INTERRUPT_STATUS, &val);
        if(ret){
            printk(KERN_ERR"read reg: 0x%04x failed\n", MISC_INTERRUPT_STATUS);
            goto done;
        }
 //       printk(KERN_ERR"read MISC_INTERRUPT_STATUS: 0x%04x\n", val);
        if(val & I_SYNC_CHG_MASK){
            temp = 0x3f;
            ret = regmap_write(tc->regmap, MISC_INTERRUPT_STATUS, temp);
            if(ret){
                printk(KERN_ERR"write reg: 0x%04x failed\n", MISC_INTERRUPT_STATUS);
                goto done;
            }
            data[0]|=0x02;
            tc358749_trace(3,  "video sync status changed, clr sync interrupt status......0x%02x........\n", data[0]);
        }

done:
        ret = regmap_read(tc->regmap_double, TC358749X_INT_STATUS, &val);
        if(ret){
           printk(KERN_ERR"read reg: 0x%04x failed\n", TC358749X_INT_STATUS);
           val = 0x07bf;
        }
//         printk(KERN_ERR"read TC358749X_INT_STATUS: 0x%04x\n", val);
        temp = val;
        tc358749_trace(3,  "clr the interrupt, val to write : 0x%02x\n", temp);
        ret = regmap_write(tc->regmap_double, TC358749X_INT_STATUS,  temp);
        if(ret){
            printk(KERN_ERR"write reg: 0x%04x failed\n", TC358749X_INT_STATUS);
           // return IRQ_HANDLED;
        }
        ret = regmap_read(tc->regmap_double, TC358749X_INT_STATUS, &val);
        if(ret){
           printk(KERN_ERR"read reg: 0x%04x failed\n", TC358749X_INT_STATUS);
         //  return IRQ_HANDLED;
        }
        if(val != 0x00){
           printk(KERN_ERR"clr interrupt failed: 0x%x..............\n", val);
        }
        if(data[0] & nl_start){
            tc->data[0] |= data[0];
            mod_delayed_work(tc->workqueue, &tc->work, msecs_to_jiffies(10));
        }
        return IRQ_HANDLED;
}


static int tc358749x_i2c_probe(struct i2c_client *i2c)
{
	struct tc358749x_priv *tc358749x;
	int ret;

	tc358749x = devm_kzalloc(&i2c->dev, sizeof(*tc358749x),
				 GFP_KERNEL);
	if (!tc358749x)
		return -ENOMEM;

	i2c_set_clientdata(i2c, tc358749x);
	tc358749x_parse_dts(i2c, tc358749x);
	memset(tc358749x->data, 0x00, sizeof(tc358749x->data));

	tc358749x->regmap = devm_regmap_init_i2c(i2c, &tc358749x_regmap_config);
	if (IS_ERR(tc358749x->regmap)) {
		ret = PTR_ERR(tc358749x->regmap);
		dev_err(&i2c->dev, "Failed to init regmap: %d\n", ret);
		return ret;
	}

	tc358749x->regmap_double= devm_regmap_init_i2c(i2c, &tc358749x_ctl_regmap_config);
	if (IS_ERR(tc358749x->regmap_double)) {
		ret = PTR_ERR(tc358749x->regmap_double);
		dev_err(&i2c->dev, "Failed to init regmap_double: %d\n", ret);
		return ret;
	}

         ret =0;
         regmap_read(tc358749x->regmap_double, TC358749X_CHIP_ID, &ret);
         if(ret != TC358749X_CHIP_ID_VAL){
		printk(KERN_ERR"Device with ID register 0x%4x is not tc358749x\n", ret);
		return -ENODEV;
	}

	mutex_init(&start_mutex);
	ret = tc_netlink_init();
	if (ret){
		 printk(KERN_ERR"@@@@tc_netlink_init irq failed, ret: %d\n", ret);
		 return ret;
	}

    tc358749x->irq = gpiod_to_irq(tc358749x->gpio_int);
	if (tc358749x->irq == -ENXIO) {
		 dev_err(&i2c->dev, "failed to get irq\n");
		 return -ENODEV;
	}
    irq_set_irq_type( tc358749x->irq, IRQ_TYPE_LEVEL_HIGH);
#if 1
	ret = devm_request_threaded_irq(&i2c->dev,tc358749x->irq, NULL, hdmiin_monitor_irq,
					(IRQF_SHARED|IRQF_ONESHOT),
					dev_name(&i2c->dev), tc358749x);
	if (ret){
		printk(KERN_ERR"@@@@tc358749x request irq failed, ret: %d\n", ret);
		return ret;
	}

    init_tc358749_hpd_work(tc358749x);
#endif

	ret = devm_snd_soc_register_component(&i2c->dev,
					      &soc_codec_dev_tc358749x,
					      &tc358749x_dai, 1);

	dev_info(&i2c->dev, "%s success\n", __func__);
	return ret;
}

static void tc358749x_i2c_remove(struct i2c_client *i2c)
{
	struct tc358749x_priv *tc358749x = i2c_get_clientdata(i2c);

	if (tc358749x->workqueue) {
		cancel_delayed_work_sync(&tc358749x->work);
		destroy_workqueue(tc358749x->workqueue);
	}
	mutex_destroy(&start_mutex);
	tc_netlink_deinit();
}

static struct i2c_driver tc358749x_i2c_driver = {
	.driver = {
		.name = "tc358749x",
	},
	.probe = tc358749x_i2c_probe,
	.remove   = tc358749x_i2c_remove,
	.id_table = tc358749x_i2c_id,
};
module_i2c_driver(tc358749x_i2c_driver);

MODULE_AUTHOR("Roy <luoxiaotan@rock-chips.com>");
MODULE_DESCRIPTION("TC358749X HDMI Audio RX ASoC Interface");
MODULE_LICENSE("GPL");
