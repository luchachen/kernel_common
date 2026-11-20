# SPDX-License-Identifier: (GPL-2.0+ OR MIT)

MPP_REVISION := "rk3399-6.18"

rk_vcodec-objs := mpp_service.o mpp_common.o mpp_iommu.o
CFLAGS_mpp_service.o += -DMPP_VERSION="\"$(MPP_REVISION)\""

rk_vcodec-$(CONFIG_ROCKCHIP_MPP_VEPU2)  += mpp_vepu2.o

obj-$(CONFIG_ROCKCHIP_MPP_SERVICE) += rk_vcodec.o
