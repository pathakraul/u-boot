// SPDX-License-Identifier: GPL-2.0+
/*
 * SBI MPXY (Message Proxy) Generic Library
 *
 * Copyright (c) 2026, Rahul Pathak <rahul.pathak@oss.qualcomm.com>
 */

#include <errno.h>
#include <log.h>
#include <malloc.h>
#include <asm/sbi.h>
#include <linux/string.h>
#include <linux/types.h>

/** Maximum number of registered protocol drivers */
#define MPXY_MAX_PROTOS		8

/**
 * SBI MPXY channel IDs data in shared memory.
 */
struct sbi_mpxy_channel_ids_data {
	/* Remaining number of channel ids */
	__le32 remaining;
	/* Returned channel ids in current function call */
	__le32 returned;
	/* Returned channel id array */
	__le32 channel_array[];
};

/**
 * MPXY Context
 */
struct mpxy_context {
	phys_addr_t		 shmem_addr;
	u32			 shmem_size;
	struct mpxy_channel	 channels[SBI_MPXY_MAX_CHANNELS];
	int			 channel_count;
};

static struct mpxy_context mpxy_ctx;
static int mpxy_proto_count;
static const struct mpxy_proto_ops *mpxy_protos[MPXY_MAX_PROTOS];

static bool mpxy_probe_done;
static bool mpxy_available;

/**
 * Protocol registration
 */
int sbi_mpxy_register_proto(const struct mpxy_proto_ops *ops)
{
	if (!ops)
		return -EINVAL;

	if (mpxy_proto_count >= MPXY_MAX_PROTOS) {
		log_err("sbi_mpxy: protocol table full, cannot register %s\n",
			ops->name ? ops->name : "unknown");
		return -ENOSPC;
	}

	mpxy_protos[mpxy_proto_count++] = ops;
	return 0;
}

/**
 * Return MPXY shared memory base pointer
 */
static inline void *shmem_base(void)
{
	return (void *)(uintptr_t)mpxy_ctx.shmem_addr;
}

/**
 * Probe MPXY extension
 */
static int mpxy_check_extension(void)
{
	long ret;

	ret = sbi_get_spec_version();
	if (ret < 0 || sbi_spec_is_0_1(ret)) {
		log_err("sbi_mpxy: SBI v0.2+ not detected\n");
		return -ENOTSUPP;
	}

	ret = sbi_probe_extension(SBI_EXT_MPXY);
	if (ret <= 0) {
		log_err("sbi_mpxy: MPXY extension not available\n");
		return -ENOTSUPP;
	}

	return 0;
}

/**
 * Setup the MPXY shared memory
 */
static int mpxy_setup_shmem(void)
{
	struct sbiret ret;

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_GET_SHMEM_SIZE,
			0, 0, 0, 0, 0, 0);
	if (ret.error) {
		log_err("sbi_mpxy: GET_SHMEM_SIZE failed (%ld)\n", ret.error);
		return -EINVAL;
	}

	mpxy_ctx.shmem_size = ret.value;

	mpxy_ctx.shmem_addr = (phys_addr_t)(uintptr_t)memalign(SBI_MPXY_SHMEM_ALIGN,
								mpxy_ctx.shmem_size);
	if (!mpxy_ctx.shmem_addr) {
		log_err("sbi_mpxy: failed to allocate %u bytes for shmem\n",
			mpxy_ctx.shmem_size);
		return -ENOMEM;
	}

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_SET_SHMEM,
			mpxy_ctx.shmem_addr, 0, 0, 0, 0, 0);
	if (ret.error) {
		log_err("sbi_mpxy: SET_SHMEM failed (%ld)\n", ret.error);
		free((void *)(uintptr_t)mpxy_ctx.shmem_addr);
		mpxy_ctx.shmem_addr = 0;
		return -EINVAL;
	}

	log_debug("sbi_mpxy: shmem at 0x%llx, size %u\n",
		  (unsigned long long)mpxy_ctx.shmem_addr,
		  mpxy_ctx.shmem_size);

	return 0;
}

/**
 * Get MPXY channels present in the system
 */
static int mpxy_scan_channels(void)
{
	struct sbi_mpxy_channel_ids_data *sdata = shmem_base();
	u32 start = 0, total = 0;
	u32 remaining, returned;
	struct sbiret ret;
	int i;

	do {
		ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_GET_CHANNEL_IDS,
				start, 0, 0, 0, 0, 0);
		if (ret.error) {
			log_err("sbi_mpxy: GET_CHANNEL_IDS failed (%ld)\n",
				ret.error);
			return -EINVAL;
		}

		remaining = le32_to_cpu(sdata->remaining);
		returned  = le32_to_cpu(sdata->returned);

		for (i = 0; i < returned; i++) {
			if (total >= SBI_MPXY_MAX_CHANNELS) {
				log_warning("sbi_mpxy: channel table full, "
					    "truncating at %d\n",
					    SBI_MPXY_MAX_CHANNELS);
				goto done;
			}
			mpxy_ctx.channels[total].channel_id =
				le32_to_cpu(sdata->channel_array[i]);
			total++;
		}

		start += returned;

	} while (remaining);

done:
	mpxy_ctx.channel_count = total;
	log_debug("sbi_mpxy: found %d channel(s)\n", total);
	return 0;
}


static void mpxy_bind_protocols(void)
{
	int i, j;

	for (i = 0; i < mpxy_ctx.channel_count; i++) {
		struct mpxy_channel *chan = &mpxy_ctx.channels[i];

		chan->proto = NULL;
		for (j = 0; j < mpxy_proto_count; j++) {
			if (mpxy_protos[j]->proto_id ==
			    chan->std_attrs.msg_proto_id) {
				chan->proto = mpxy_protos[j];
				break;
			}
		}

		if (!chan->proto)
			log_warning("sbi_mpxy: no driver for channel 0x%x "
				    "protocol 0x%x\n",
				    chan->channel_id,
				    chan->std_attrs.msg_proto_id);
		else
			log_debug("sbi_mpxy: channel 0x%x bound to %s\n",
				  chan->channel_id, chan->proto->name);
	}
}

int sbi_mpxy_probe(void)
{
	int i, ret;

	if (mpxy_probe_done)
		return mpxy_available ? 0 : -ENOTSUPP;

	mpxy_probe_done = true;

	ret = mpxy_check_extension();
	if (ret)
		goto fail;

	ret = mpxy_setup_shmem();
	if (ret)
		goto fail;

	ret = mpxy_scan_channels();
	if (ret)
		goto fail;

	for (i = 0; i < mpxy_ctx.channel_count; i++) {
		ret = sbi_mpxy_read_attrs(&mpxy_ctx.channels[i], 0,
					  sizeof(struct sbi_mpxy_channel_attrs) /
					  sizeof(u32),
					  (u32 *)&mpxy_ctx.channels[i].std_attrs);
		if (ret)
			goto fail;
	}

	mpxy_bind_protocols();

	mpxy_available = true;
	return 0;

fail:
	mpxy_available = false;
	return ret;
}

bool sbi_mpxy_is_available(void)
{
	return mpxy_available;
}

int sbi_mpxy_channel_count(void)
{
	if (!sbi_mpxy_is_available())
		return 0;

	return mpxy_ctx.channel_count;
}

struct mpxy_channel *sbi_mpxy_get_channel(int channel_id)
{
	if (channel_id < 0 || channel_id >= mpxy_ctx.channel_count)
		return NULL;
	return &mpxy_ctx.channels[channel_id];
}

struct mpxy_channel *sbi_mpxy_find_channel(u32 channel_id)
{
	int i;

	for (i = 0; i < mpxy_ctx.channel_count; i++) {
		if (mpxy_ctx.channels[i].channel_id == channel_id)
			return &mpxy_ctx.channels[i];
	}
	return NULL;
}

/**
 * Return pointer to the MPXY shared memory
 */
void *sbi_mpxy_shmem_ptr(void)
{
	if (!sbi_mpxy_is_available())
		return NULL;
	return shmem_base();
}

/**
 * Get the MPXY shared memory size
 */
u32 sbi_mpxy_shmem_size(void)
{
	if (!sbi_mpxy_is_available())
		return 0;

	return mpxy_ctx.shmem_size;
}

/**
 * sbi_mpxy_read_attrs() - Read a contiguous range of channel attributes
 *
 * @chan:		Target channel
 * @base_attr_id:	First attribute ID in the range
 * @attr_count:		Number of attributes to read
 * @attrs_buf:		Output buffer (attr_count u32 words)
 */
int sbi_mpxy_read_attrs(struct mpxy_channel *chan, u32 base_attr_id,
			u32 attr_count, u32 *attrs_buf)
{
	struct sbiret ret;
	__le32 *shmem;
	u32 end_id;
	int i;

	if (!chan || !attr_count || !attrs_buf)
		return -EINVAL;

	if (attr_count > mpxy_ctx.shmem_size / sizeof(u32))
		return -EINVAL;

	shmem = (__le32 *)shmem_base();
	if (!shmem)
		return -ENXIO;

	end_id = base_attr_id + attr_count - 1;

	if (base_attr_id < SBI_MPXY_ATTR_STD_ATTR_MAX_IDX) {
		/* Standard attributes */
		if (end_id >= SBI_MPXY_ATTR_STD_ATTR_MAX_IDX)
			return -EINVAL;

		ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_READ_ATTRS,
				chan->channel_id, base_attr_id, attr_count,
				0, 0, 0);
		if (ret.error)
			return -EINVAL;

		for (i = 0; i < attr_count; i++)
			attrs_buf[i] = le32_to_cpu(shmem[i]);

		return 0;
	}

	if (base_attr_id >= SBI_MPXY_ATTR_MSGPROTO_ATTR_START &&
	    end_id < SBI_MPXY_ATTR_MSGPROTO_ATTR_END) {
		/* Protocol-specific attributes */
		if (!chan->proto || !chan->proto->readattr)
			return -ENOSYS;

		ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_READ_ATTRS,
				chan->channel_id, base_attr_id, attr_count,
				0, 0, 0);
		if (ret.error)
			return -EINVAL;

		for (i = 0; i < attr_count; i++)
			attrs_buf[i] = le32_to_cpu(shmem[i]);

		return 0;
	}

	return -EINVAL;
}

/**
 * sbi_mpxy_write_attrs() - Write a contiguous range of channel attributes
 *
 * @chan:		Target channel
 * @base_attr_id:	First attribute ID in the range
 * @attr_count:		Number of attributes to write
 * @attrs_buf:		Input buffer (attr_count u32 words)
 */
int sbi_mpxy_write_attrs(struct mpxy_channel *chan, u32 base_attr_id,
			 u32 attr_count, u32 *attrs_buf)
{
	struct sbiret ret;
	__le32 *shmem;
	u32 end_id;
	int i;

	if (!chan || !attr_count || !attrs_buf)
		return -EINVAL;

	if (attr_count > mpxy_ctx.shmem_size / sizeof(u32))
		return -EINVAL;

	shmem = (__le32 *)shmem_base();
	if (!shmem)
		return -ENXIO;

	end_id = base_attr_id + attr_count - 1;

	if (base_attr_id < SBI_MPXY_ATTR_STD_ATTR_MAX_IDX) {
		/* Standard attributes */
		if (end_id >= SBI_MPXY_ATTR_STD_ATTR_MAX_IDX)
			return -EINVAL;

		for (i = 0; i < attr_count; i++)
			shmem[i] = cpu_to_le32(attrs_buf[i]);

		ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_WRITE_ATTRS,
				chan->channel_id, base_attr_id, attr_count,
				0, 0, 0);
		return ret.error ? -EINVAL : 0;
	}

	if (base_attr_id >= SBI_MPXY_ATTR_MSGPROTO_ATTR_START &&
	    end_id < SBI_MPXY_ATTR_MSGPROTO_ATTR_END) {
		/* Protocol-specific attributes */
		if (!chan->proto || !chan->proto->writeattr)
			return -ENOSYS;

		for (i = 0; i < attr_count; i++) {
			ret.error = chan->proto->writeattr(chan,
							   base_attr_id + i,
							   attrs_buf[i]);
			if (ret.error)
				return ret.error;
		}
		return 0;
	}

	return -EINVAL;
}

/**
 * sbi_mpxy_send_message_with_resp() - Send a message and receive a response
 */
int sbi_mpxy_send_message_with_resp(struct mpxy_channel *chan, u32 msg_id,
				    void *tx, unsigned long tx_len,
				    void *rx, unsigned long max_rx_len,
				    unsigned long *rx_len)
{
	unsigned long rx_bytes;
	struct sbiret ret;
	void *shmem;

	if (!chan)
		return -EINVAL;
	if (!tx && tx_len)
		return -EINVAL;

	shmem = sbi_mpxy_shmem_ptr();
	if (!shmem)
		return -ENXIO;

	if (tx_len)
		memcpy(shmem, tx, tx_len);

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_SEND_MSG_WITH_RESP,
			chan->channel_id, msg_id, tx_len, 0, 0, 0);
	if (ret.error)
		return -EINVAL;

	if (rx) {
		rx_bytes = ret.value;
		if (rx_bytes > max_rx_len)
			return -ENOSPC;
		memcpy(rx, shmem, rx_bytes);
		if (rx_len)
			*rx_len = rx_bytes;
	}

	return 0;
}

/**
 * sbi_mpxy_send_message_without_resp() - Send a message with no response
 */
int sbi_mpxy_send_message_without_resp(struct mpxy_channel *chan, u32 msg_id,
				       void *tx, unsigned long tx_len)
{
	struct sbiret ret;
	void *shmem;

	if (!chan)
		return -EINVAL;
	if (!tx && tx_len)
		return -EINVAL;

	shmem = sbi_mpxy_shmem_ptr();
	if (!shmem)
		return -ENXIO;

	if (tx_len)
		memcpy(shmem, tx, tx_len);

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_SEND_MSG_WITHOUT_RESP,
			chan->channel_id, msg_id, tx_len, 0, 0, 0);

	return ret.error ? -EINVAL : 0;
}

/**
 * sbi_mpxy_send() - Word-oriented send used by the mpxy command
 *
 * tx[0] = msg_id, tx[1..n-1] = payload words.
 * Wraps sbi_mpxy_send_message_with_resp().
 */
int sbi_mpxy_send(struct mpxy_channel *chan, u32 *tx, int tx_words,
		  u32 *rx, int *rx_words)
{
	unsigned long rx_len = 0;
	unsigned long tx_len;
	u32 msg_id;
	int ret;

	if (!chan || !tx || !rx || !rx_words)
		return -EINVAL;

	if (tx_words < 1)
		return -EINVAL;

	msg_id = tx[0];
	tx_len = (tx_words - 1) * sizeof(u32);

	ret = sbi_mpxy_send_message_with_resp(chan, msg_id,
					      tx_words > 1 ? &tx[1] : NULL,
					      tx_len,
					      rx,
					      (unsigned long)(*rx_words) * sizeof(u32),
					      &rx_len);
	if (ret)
		return ret;

	*rx_words = (int)(rx_len / sizeof(u32));
	return 0;
}
