/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2015 Regents of the University of California
 * Copyright (c) 2020 Western Digital Corporation or its affiliates.
 *
 * Taken from Linux arch/riscv/include/asm/sbi.h
 */

#ifndef _ASM_RISCV_SBI_H
#define _ASM_RISCV_SBI_H

#include <linux/types.h>
#include <compiler.h>

enum sbi_ext_id {
	SBI_EXT_0_1_SET_TIMER = 0x0,
	SBI_EXT_0_1_CONSOLE_PUTCHAR = 0x1,
	SBI_EXT_0_1_CONSOLE_GETCHAR = 0x2,
	SBI_EXT_0_1_CLEAR_IPI = 0x3,
	SBI_EXT_0_1_SEND_IPI = 0x4,
	SBI_EXT_0_1_REMOTE_FENCE_I = 0x5,
	SBI_EXT_0_1_REMOTE_SFENCE_VMA = 0x6,
	SBI_EXT_0_1_REMOTE_SFENCE_VMA_ASID = 0x7,
	SBI_EXT_0_1_SHUTDOWN = 0x8,
	SBI_EXT_BASE = 0x10,
	SBI_EXT_TIME = 0x54494D45,
	SBI_EXT_IPI = 0x735049,
	SBI_EXT_RFENCE = 0x52464E43,
	SBI_EXT_HSM = 0x48534D,
	SBI_EXT_SRST = 0x53525354,
	SBI_EXT_PMU = 0x504D55,
	SBI_EXT_DBCN = 0x4442434E,
	SBI_EXT_SUSP = 0x53555350,
	SBI_EXT_CPPC = 0x43505043,
	SBI_EXT_NACL = 0x4E41434C,
	SBI_EXT_STA = 0x535441,
	SBI_EXT_SSE = 0x535345,
	SBI_EXT_FWFT = 0x46574654,
	SBI_EXT_DBTR = 0x44425452,
	SBI_EXT_MPXY = 0x4D505859,
};

enum sbi_ext_base_fid {
	SBI_EXT_BASE_GET_SPEC_VERSION = 0,
	SBI_EXT_BASE_GET_IMP_ID,
	SBI_EXT_BASE_GET_IMP_VERSION,
	SBI_EXT_BASE_PROBE_EXT,
	SBI_EXT_BASE_GET_MVENDORID,
	SBI_EXT_BASE_GET_MARCHID,
	SBI_EXT_BASE_GET_MIMPID,
};

enum sbi_ext_time_fid {
	SBI_EXT_TIME_SET_TIMER = 0,
};

enum sbi_ext_ipi_fid {
	SBI_EXT_IPI_SEND_IPI = 0,
};

enum sbi_ext_rfence_fid {
	SBI_EXT_RFENCE_REMOTE_FENCE_I = 0,
	SBI_EXT_RFENCE_REMOTE_SFENCE_VMA,
	SBI_EXT_RFENCE_REMOTE_SFENCE_VMA_ASID,
	SBI_EXT_RFENCE_REMOTE_HFENCE_GVMA_VMID,
	SBI_EXT_RFENCE_REMOTE_HFENCE_GVMA,
	SBI_EXT_RFENCE_REMOTE_HFENCE_VVMA_ASID,
	SBI_EXT_RFENCE_REMOTE_HFENCE_VVMA,
};

enum sbi_ext_hsm_fid {
	SBI_EXT_HSM_HART_START = 0,
	SBI_EXT_HSM_HART_STOP,
	SBI_EXT_HSM_HART_STATUS,
	SBI_EXT_HSM_HART_SUSPEND,
};

enum sbi_hsm_hart_status {
	SBI_HSM_HART_STATUS_STARTED = 0,
	SBI_HSM_HART_STATUS_STOPPED,
	SBI_HSM_HART_STATUS_START_PENDING,
	SBI_HSM_HART_STATUS_STOP_PENDING,
	SBI_HSM_HART_STATUS_SUSPEND_PENDING,
	SBI_HSM_HART_STATUS_RESUME_PENDING,
};

enum sbi_ext_srst_fid {
	SBI_EXT_SRST_RESET = 0,
};

enum sbi_srst_reset_type {
	SBI_SRST_RESET_TYPE_SHUTDOWN = 0,
	SBI_SRST_RESET_TYPE_COLD_REBOOT,
	SBI_SRST_RESET_TYPE_WARM_REBOOT,
};

enum sbi_srst_reset_reason {
	SBI_SRST_RESET_REASON_NONE = 0,
	SBI_SRST_RESET_REASON_SYS_FAILURE,
};

enum sbi_ext_dbcn_fid {
	SBI_EXT_DBCN_CONSOLE_WRITE = 0,
	SBI_EXT_DBCN_CONSOLE_READ,
	SBI_EXT_DBCN_CONSOLE_WRITE_BYTE,
};

/* MPXY Standard Channel Attribute IDs */
enum sbi_mpxy_attr_id {
	SBI_MPXY_ATTR_MSG_PROT_ID		= 0x00000000,
	SBI_MPXY_ATTR_MSG_PROT_VER		= 0x00000001,
	SBI_MPXY_ATTR_MSG_MAX_LEN		= 0x00000002,
	SBI_MPXY_ATTR_MSG_SEND_TIMEOUT		= 0x00000003,
	SBI_MPXY_ATTR_MSG_COMPLETION_TIMEOUT	= 0x00000004,
	SBI_MPXY_ATTR_CHANNEL_CAPABILITY	= 0x00000005,
	SBI_MPXY_ATTR_SSE_EVENT_ID		= 0x00000006,
	SBI_MPXY_ATTR_MSI_CONTROL		= 0x00000007,
	SBI_MPXY_ATTR_MSI_ADDR_LO		= 0x00000008,
	SBI_MPXY_ATTR_MSI_ADDR_HI		= 0x00000009,
	SBI_MPXY_ATTR_MSI_DATA			= 0x0000000A,
	SBI_MPXY_ATTR_EVENTS_STATE_CONTROL	= 0x0000000B,
	SBI_MPXY_ATTR_STD_ATTR_MAX_IDX,
	SBI_MPXY_ATTR_MSGPROTO_ATTR_START	= 0x80000000,
	SBI_MPXY_ATTR_MSGPROTO_ATTR_END		= 0xffffffff,
};

/* MPXY Function IDs */
enum sbi_ext_mpxy_fid {
	SBI_EXT_MPXY_GET_SHMEM_SIZE = 0,
	SBI_EXT_MPXY_SET_SHMEM,
	SBI_EXT_MPXY_GET_CHANNEL_IDS,
	SBI_EXT_MPXY_READ_ATTRS,
	SBI_EXT_MPXY_WRITE_ATTRS,
	SBI_EXT_MPXY_SEND_MSG_WITH_RESP,
	SBI_EXT_MPXY_SEND_MSG_WITHOUT_RESP,
};

#ifdef CONFIG_SBI_V01
#define SBI_EXT_SET_TIMER		SBI_EXT_0_1_SET_TIMER
#define SBI_FID_SET_TIMER		0
#define SBI_EXT_SEND_IPI		SBI_EXT_0_1_SEND_IPI
#define SBI_FID_SEND_IPI		0
#define SBI_EXT_REMOTE_FENCE_I		SBI_EXT_0_1_REMOTE_FENCE_I
#define SBI_FID_REMOTE_FENCE_I		0
#define SBI_EXT_REMOTE_SFENCE_VMA	SBI_EXT_0_1_REMOTE_SFENCE_VMA
#define SBI_FID_REMOTE_SFENCE_VMA	0
#define SBI_EXT_REMOTE_SFENCE_VMA_ASID	SBI_EXT_0_1_REMOTE_SFENCE_VMA_ASID
#define SBI_FID_REMOTE_SFENCE_VMA_ASID	0
#else
#define SBI_EXT_SET_TIMER		SBI_EXT_TIME
#define SBI_FID_SET_TIMER		SBI_EXT_TIME_SET_TIMER
#define SBI_EXT_SEND_IPI		SBI_EXT_IPI
#define SBI_FID_SEND_IPI		SBI_EXT_IPI_SEND_IPI
#define SBI_EXT_REMOTE_FENCE_I		SBI_EXT_RFENCE
#define SBI_FID_REMOTE_FENCE_I		SBI_EXT_RFENCE_REMOTE_FENCE_I
#define SBI_EXT_REMOTE_SFENCE_VMA	SBI_EXT_RFENCE
#define SBI_FID_REMOTE_SFENCE_VMA	SBI_EXT_RFENCE_REMOTE_SFENCE_VMA
#define SBI_EXT_REMOTE_SFENCE_VMA_ASID	SBI_EXT_RFENCE
#define SBI_FID_REMOTE_SFENCE_VMA_ASID	SBI_EXT_RFENCE_REMOTE_SFENCE_VMA_ASID
#endif

/* SBI spec version fields */
#define SBI_SPEC_VERSION_DEFAULT	0x1
#define SBI_SPEC_VERSION_MAJOR_SHIFT	24
#define SBI_SPEC_VERSION_MAJOR_MASK	0x7f
#define SBI_SPEC_VERSION_MINOR_MASK	0xffffff

/* SBI return error codes */
#define SBI_SUCCESS			0
#define SBI_ERR_FAILURE			-1
#define SBI_ERR_NOT_SUPPORTED		-2
#define SBI_ERR_INVALID_PARAM		-3
#define SBI_ERR_DENIED			-4
#define SBI_ERR_INVALID_ADDRESS		-5

/* SBI MPXY extension defines */
#define SBI_MPXY_MAX_CHANNELS		16
#define SBI_MPXY_MAX_MSG_WORDS		64
#define SBI_MPXY_SHMEM_ALIGN		4096
#define SBI_MPXY_MSGPROTO_RPMI_ID	0x0

struct sbiret {
	long error;
	long value;
};

struct mpxy_channel;

/**
 * struct mpxy_proto_ops - Message protocol driver operations
 *
 * @proto_id:	Protocol identifier
 * @name:	Protocol name
 * @readattr:	Read a protocol-specific attribute (attr_id >= 0x80000000)
 * @writeattr:	Write a protocol-specific attribute
 * @send:	Send a message and receive a response
 */
struct mpxy_proto_ops {
	u32		 proto_id;
	const char	*name;

	int (*readattr)(struct mpxy_channel *chan, u32 attr_id, u32 *attr_val);
	int (*writeattr)(struct mpxy_channel *chan, u32 attr_id, u32 attr_val);
};

/* Standard channel attributes as returned by firmware */
struct sbi_mpxy_channel_attrs {
	u32 msg_proto_id;
	u32 msg_proto_version;
	u32 msg_max_len;
	u32 msg_send_timeout;
	u32 msg_completion_timeout;
	u32 capability;
	u32 sse_event_id;
	u32 msi_control;
	u32 msi_addr_lo;
	u32 msi_addr_hi;
	u32 msi_data;
	u32 events_state_ctrl;
};

/*
 * struct mpxy_channel - Represents a single MPXY channel
 *
 * @channel_id:	MPXY Channel ID
 * @std_attrs:	MPXY channel standard attributes
 * @proto:	Pointer to the protocol driver instance
 */
struct mpxy_channel {
	u32				 channel_id;
	struct sbi_mpxy_channel_attrs	 std_attrs;
	const struct mpxy_proto_ops	*proto;
};

struct sbiret sbi_ecall(int ext, int fid, unsigned long arg0,
			unsigned long arg1, unsigned long arg2,
			unsigned long arg3, unsigned long arg4,
			unsigned long arg5);

#ifdef CONFIG_SBI_V01
void sbi_console_putchar(int ch);
int sbi_console_getchar(void);
void sbi_clear_ipi(void);
void sbi_shutdown(void);
void sbi_send_ipi(const unsigned long *hart_mask);
void sbi_remote_fence_i(const unsigned long *hart_mask);
void sbi_remote_sfence_vma(const unsigned long *hart_mask,
			   unsigned long start,
			   unsigned long size);
void sbi_remote_sfence_vma_asid(const unsigned long *hart_mask,
				unsigned long start,
				unsigned long size,
				unsigned long asid);
#endif

/* Get the major version of SBI */
static inline unsigned long sbi_major_version(long version)
{
	return (version >> SBI_SPEC_VERSION_MAJOR_SHIFT) &
		SBI_SPEC_VERSION_MAJOR_MASK;
}

/* Get the minor version of SBI */
static inline unsigned long sbi_minor_version(long version)
{
	return (version & SBI_SPEC_VERSION_MINOR_MASK);
}

/* Check if current SBI specification version is 0.1 or not */
static inline int sbi_spec_is_0_1(long version)
{
	return (version == SBI_SPEC_VERSION_DEFAULT) ? 1 : 0;
}

void sbi_set_timer(uint64_t stime_value);
long sbi_get_spec_version(void);
int sbi_get_impl_id(void);
int sbi_get_impl_version(long *version);
int sbi_probe_extension(int ext);
int sbi_get_mvendorid(long *mvendorid);
int sbi_get_marchid(long *marchid);
int sbi_get_mimpid(long *mimpid);
void sbi_srst_reset(unsigned long type, unsigned long reason);
int sbi_dbcn_write_byte(unsigned char ch);

/**
 * sbi_set_timer() - Program the next timer event
 * @stime_value:	Absolute time value at which the timer should fire
 */
void sbi_set_timer(uint64_t stime_value);

/**
 * sbi_get_spec_version() - Get the SBI specification version implemented
 *			    by the running SBI implementation
 */
long sbi_get_spec_version(void);

/**
 * sbi_get_impl_id() - Get the SBI implementation ID
 */
int sbi_get_impl_id(void);

/**
 * sbi_get_impl_version() - Get the SBI implementation version
 * @version:	Output pointer to store the implementation version
 */
int sbi_get_impl_version(long *version);

/**
 * sbi_probe_extension() - Check whether an SBI extension is available
 * @ext:	SBI extension ID to probe
 */
int sbi_probe_extension(int ext);

/**
 * sbi_get_mvendorid() - Get the value of the mvendorid CSR
 * @mvendorid:	Output pointer to store the mvendorid value
 */
int sbi_get_mvendorid(long *mvendorid);

/**
 * sbi_get_marchid() - Get the value of the marchid CSR
 * @marchid:	Output pointer to store the marchid value
 */
int sbi_get_marchid(long *marchid);

/**
 * sbi_get_mimpid() - Get the value of the mimpid CSR
 * @mimpid:	Output pointer to store the mimpid value
 */
int sbi_get_mimpid(long *mimpid);

/**
 * sbi_srst_reset() - Request a system reset via the SBI SRST extension
 * @type:	Reset type (e.g. shutdown, cold reboot, warm reboot)
 * @reason:	Reset reason code
 */
void sbi_srst_reset(unsigned long type, unsigned long reason);

/**
 * sbi_dbcn_write_byte() - Write a single byte via the SBI Debug Console
 *			   extension
 * @ch:		Byte to write
 */
int sbi_dbcn_write_byte(unsigned char ch);

/**
 * sbi_mpxy_register_proto() - Register a message protocol driver
 * @ops:	Protocol ops to register
 */
int sbi_mpxy_register_proto(const struct mpxy_proto_ops *ops);

/**
 * sbi_mpxy_probe() - Probe MPXY extension, set up shmem, scan channels
 */
int sbi_mpxy_probe(void);

/**
 * sbi_mpxy_is_available() - Check whether MPXY was successfully probed
 */
bool sbi_mpxy_is_available(void);

/**
 * sbi_mpxy_shmem_ptr() - Return pointer to the shared memory window
 */
void *sbi_mpxy_shmem_ptr(void);

/**
 * sbi_mpxy_shmem_size() - Return size of shared memory in bytes
 */
u32 sbi_mpxy_shmem_size(void);

/**
 * sbi_mpxy_channel_count() - Return number of discovered channels
 */
int sbi_mpxy_channel_count(void);

/**
 * sbi_mpxy_get_channel() - Get channel by index
 * @channel_id:	Index in [0, sbi_mpxy_channel_count())
 */
struct mpxy_channel *sbi_mpxy_get_channel(int channel_id);

/**
 * sbi_mpxy_find_channel() - Find channel by channel ID
 * @channel_id:	Channel ID to search for
 */
struct mpxy_channel *sbi_mpxy_find_channel(u32 channel_id);

/**
 * sbi_mpxy_read_attrs() - Read a contiguous range of channel attributes
 * @chan:		Target channel
 * @base_attr_id:	First attribute ID in the range
 * @attr_count:		Number of attributes to read
 * @attrs_buf:		Output buffer (attr_count u32 words)
 */
int sbi_mpxy_read_attrs(struct mpxy_channel *chan, u32 base_attr_id,
			u32 attr_count, u32 *attrs_buf);

/**
 * sbi_mpxy_write_attrs() - Write a contiguous range of channel attributes
 *
 * @chan:		Target channel
 * @base_attr_id:	First attribute ID in the range
 * @attr_count:		Number of attributes to write
 * @attrs_buf:		Input buffer (attr_count u32 words)
 */
int sbi_mpxy_write_attrs(struct mpxy_channel *chan, u32 base_attr_id,
			 u32 attr_count, u32 *attrs_buf);

/**
 * sbi_mpxy_send_message_with_resp() - Send a message and receive a response
 * @chan:	Target channel
 * @msg_id:	Message ID
 * @tx:		TX payload buffer (copied into shmem before ecall)
 * @tx_len:	TX payload length in bytes
 * @rx:		RX buffer (copied from shmem after ecall)
 * @max_rx_len:	RX buffer capacity in bytes
 * @rx_len:	Output: actual response length in bytes (from sret.value)
 */
int sbi_mpxy_send_message_with_resp(struct mpxy_channel *chan, u32 msg_id,
				    void *tx, unsigned long tx_len,
				    void *rx, unsigned long max_rx_len,
				    unsigned long *rx_len);

/**
 * sbi_mpxy_send_message_without_resp() - Send a message with no response
 * @chan:	Target channel
 * @msg_id:	Message ID
 * @tx:		TX payload buffer
 * @tx_len:	TX payload length in bytes
 */
int sbi_mpxy_send_message_without_resp(struct mpxy_channel *chan, u32 msg_id,
				       void *tx, unsigned long tx_len);

/**
 * sbi_mpxy_send() - Word-oriented send used by the mpxy command
 * @chan:	Target channel
 * @tx:		tx[0]=msg_id, tx[1..n-1]=payload words
 * @tx_words:	Total words including msg_id
 * @rx:		Receive buffer
 * @rx_words:	In: capacity; Out: words received
 */
int sbi_mpxy_send(struct mpxy_channel *chan, u32 *tx, int tx_words,
		  u32 *rx, int *rx_words);

#endif
