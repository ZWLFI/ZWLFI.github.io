#ifndef _PLATOS_IGB_UAPI_H_
#define _PLATOS_IGB_UAPI_H_

#include <linux/types.h>
#include <linux/ioctl.h>

#define PLATOS_MAX_QUEUES 8

struct platos_ioc_st {
	__u8		disable_on_close;
	__u8		jumbo_mode;
	__u16		mtu;
	__u16		rx_max_size;
	__u32		tx_num_queues;
	__u32		rx_num_queues;
	__u32		rx_ring_size;
	__u32		tx_ring_size;
	__u64		rx_ring_dma[PLATOS_MAX_QUEUES];
	__u64		tx_ring_dma[PLATOS_MAX_QUEUES];
};

struct platos_nic_info_st {
	__u32		rx_bd_rd_prefetch;
	__u32		tx_bd_rd_prefetch;
	__u32		caps;
	__u8		hw_dma_cap;
	__u8		dev_type; /* 0=i350 */
};

#define PLATOS_NIC_IOC_MAGIC   'F'
#define PLATOS_NIC_IOC_COMM     _IOW(PLATOS_NIC_IOC_MAGIC, 1, struct platos_ioc_st)
#define PLATOS_NIC_IOC_SET_MODE _IOW(PLATOS_NIC_IOC_MAGIC, 2, int)
#define PLATOS_NIC_IOC_GET_MODE _IOR(PLATOS_NIC_IOC_MAGIC, 3, int)
#define PLATOS_NIC_IOC_GET_INFO _IOR(PLATOS_NIC_IOC_MAGIC, 4, struct platos_nic_info_st)

#endif /* _PLATOS_IGB_UAPI_H_ */