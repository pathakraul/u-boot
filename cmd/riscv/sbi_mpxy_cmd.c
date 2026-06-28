// SPDX-License-Identifier: GPL-2.0+
/*
 * SBI MPXY U-Boot Command + RPMI Protocol Driver
 * Copyright (c) 2026, Rahul Pathak <rahul.pathak@oss.qualcomm.com>
 */

#include <command.h>
#include <errno.h>
#include <vsprintf.h>
#include <asm/sbi.h>
#include <linux/string.h>
#include <linux/types.h>

/**
 * RPMI protocol driver
 */

/** RPMI Protocol ID assigned for MPXY */
#define SBI_MPXY_MSGPROTO_RPMI_ID	0x0

static int rpmi_readattr(struct mpxy_channel *chan, u32 attr_id, u32 *attr_val)
{
	struct sbiret ret;
	u32 *shmem;

	shmem = sbi_mpxy_shmem_ptr();
	if (!shmem)
		return -ENXIO;

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_READ_ATTRS,
			chan->channel_id, attr_id, 1, 0, 0, 0);
	if (ret.error)
		return -EINVAL;

	*attr_val = shmem[0];
	return 0;
}

static int rpmi_writeattr(struct mpxy_channel *chan, u32 attr_id, u32 attr_val)
{
	struct sbiret ret;
	u32 *shmem;

	shmem = sbi_mpxy_shmem_ptr();
	if (!shmem)
		return -ENXIO;

	shmem[0] = attr_val;

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_WRITE_ATTRS,
			chan->channel_id, attr_id, 1, 0, 0, 0);

	if (ret.error)
		return -EINVAL;

	return 0;
}

/**
 * For RPMI the mpxy message_id is the service_id.
 * In the mpxy send command, the first argument
 * to the mpxy send is the channel_id followed by service_id and
 * then the optional payload words all separated by space.
 *
 * mpxy send <channel_id> <service_id> [<payload_word> <payload_word> ... <payload_word>]
 */
static int rpmi_send(struct mpxy_channel *chan, u32 *tx, int tx_words,
		     u32 *rx, int *rx_words)
{
	struct sbiret ret;
	u32 *shmem;
	u32 shmem_words;
	unsigned long resp_data_len = 0;
	u32 msg_id;
	int payload_words, i;

	shmem = sbi_mpxy_shmem_ptr();
	if (!shmem)
		return -ENXIO;

	/*
	 * ecall layout for SEND_MSG_WITH_RESP:
	 *	a0 = channel_id
	 *	a1 = msg_id		(RPMI service_id, passed as ecall arg)
	 *	a2 = msg_data_len	(payload bytes in shmem, excluding msg_id)
	 *	a3 = &resp_data_len	(non-NULL = with response)
	 *
	 *	tx[0] = msg_id  (RPMI service_id)
	 *	tx[1:n-1] = payload words written to shmem
	 *	Shmem contains raw payload only, no RPMI header.
	 */
	if (tx_words < 1)
		return -EINVAL;

	msg_id = tx[0];
	payload_words = tx_words - 1;

	shmem_words = sbi_mpxy_shmem_size() / sizeof(u32);
	if ((u32)payload_words > shmem_words) {
		log_err("rpmi: payload %d words exceeds shmem capacity %u\n",
			payload_words, shmem_words);
		return -EINVAL;
	}

	/* Copy payload words into shmem, skip tx[0] which is msg_id */
	for (i = 0; i < payload_words; i++)
		shmem[i] = tx[1 + i];

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_SEND_MSG_WITH_RESP,
			chan->channel_id, msg_id,
			(unsigned long)payload_words * sizeof(u32),
			(unsigned long)&resp_data_len, 0, 0);

	if (ret.error)
		return -EINVAL;

	/* Read response back from shmem */
	*rx_words = (int)(ret.value / sizeof(u32));
	if (*rx_words > (int)shmem_words)
		*rx_words = (int)shmem_words;

	for (i = 0; i < *rx_words; i++)
		rx[i] = shmem[i];

	return 0;
}

static const struct mpxy_proto_ops rpmi_proto_ops = {
	.proto_id	= SBI_MPXY_MSGPROTO_RPMI_ID,
	.name		= "RPMI",
	.readattr	= rpmi_readattr,
	.writeattr	= rpmi_writeattr,
	.send		= rpmi_send,
};

static int cmd_mpxy_probed(void)
{
	static bool proto_registered;
	int ret;

	if (!proto_registered) {
		ret = sbi_mpxy_register_proto(&rpmi_proto_ops);
		if (ret) {
			printf("Failed to register RPMI protocol (%d)\n", ret);
			return CMD_RET_FAILURE;
		}
		proto_registered = true;
	}

	ret = sbi_mpxy_probe();
	if (ret) {
		printf("MPXY not available (error %d)\n", ret);
		return CMD_RET_FAILURE;
	}

	return 0;
}

/**
 * mpxy list
 *
 * List the mpxy channels
 */
static int do_mpxy_list(struct cmd_tbl *cmdtp, int flag, int argc,
			char *const argv[])
{
	int i, count;

	if (cmd_mpxy_probed())
		return CMD_RET_FAILURE;

	count = sbi_mpxy_channel_count();
	for (i = 0; i < count; i++) {
		struct mpxy_channel *chan = sbi_mpxy_get_channel(i);

		if (!chan)
			continue;

		printf("Channel 0x%x: %s (proto_id=0x%x, ver=0x%x)\n",
			chan->channel_id,
			chan->proto ? chan->proto->name : "Unknown protocol",
			chan->std_attrs.msg_proto_id,
			chan->std_attrs.msg_proto_version);
	}

	printf("sbi_mpxy: found %d channels\n", count);
	return CMD_RET_SUCCESS;
}

/**
 * mpxy readattr <channel_id> <attr_id>
 *
 * Read the attribute on a channel
 */
static int do_mpxy_readattr(struct cmd_tbl *cmdtp, int flag, int argc,
			    char *const argv[])
{
	struct mpxy_channel *chan;
	u32 chan_id, attr_id, attr_val;
	int ret;

	if (argc < 3)
		return CMD_RET_USAGE;

	if (cmd_mpxy_probed())
		return CMD_RET_FAILURE;

	chan_id = simple_strtoul(argv[1], NULL, 0);
	attr_id = simple_strtoul(argv[2], NULL, 0);

	chan = sbi_mpxy_find_channel(chan_id);
	if (!chan) {
		printf("Channel 0x%x not found\n", chan_id);
		return CMD_RET_FAILURE;
	}

	ret = sbi_mpxy_read_attr(chan, attr_id, &attr_val);
	if (ret) {
		printf("Read attr 0x%x on channel 0x%x failed (%d)\n",
		       attr_id, chan_id, ret);
		return CMD_RET_FAILURE;
	}

	printf("Channel 0x%x: attr[0x%x] = 0x%x\n", chan_id, attr_id, attr_val);
	return CMD_RET_SUCCESS;
}

/**
 * Attribute name tables
 */

/* Standard MPXY attribute names, indexed by attr_id */
static const char * const mpxy_std_attr_names[] = {
	[SBI_MPXY_ATTR_MSG_PROT_ID]		= "MSG_PROT_ID",
	[SBI_MPXY_ATTR_MSG_PROT_VER]		= "MSG_PROT_VER",
	[SBI_MPXY_ATTR_MSG_MAX_LEN]		= "MSG_MAX_LEN",
	[SBI_MPXY_ATTR_MSG_SEND_TIMEOUT]	= "MSG_SEND_TIMEOUT",
	[SBI_MPXY_ATTR_MSG_COMPLETION_TIMEOUT]	= "MSG_COMPLETION_TIMEOUT",
	[SBI_MPXY_ATTR_CHANNEL_CAPABILITY]	= "CHANNEL_CAPABILITY",
	[SBI_MPXY_ATTR_SSE_EVENT_ID]		= "SSE_EVENT_ID",
	[SBI_MPXY_ATTR_MSI_CONTROL]		= "MSI_CONTROL",
	[SBI_MPXY_ATTR_MSI_ADDR_LO]		= "MSI_ADDR_LO",
	[SBI_MPXY_ATTR_MSI_ADDR_HI]		= "MSI_ADDR_HI",
	[SBI_MPXY_ATTR_MSI_DATA]		= "MSI_DATA",
	[SBI_MPXY_ATTR_EVENTS_STATE_CONTROL]	= "EVENTS_STATE_CONTROL",
};

/* RPMI protocol-specific attribute names */
struct mpxy_attr_name {
	u32		 attr_id;
	const char	*name;
};

static const struct mpxy_attr_name rpmi_proto_attr_names[] = {
	{ 0x80000000, "SERVICEGROUP_ID"		},
	{ 0x80000001, "SERVICEGROUP_VERSION"	},
	{ 0x80000002, "IMPLEMENTATION_ID"	},
	{ 0x80000003, "IMPLEMENTATION_VER"	},
};

static const char *rpmi_proto_attr_name(u32 attr_id)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(rpmi_proto_attr_names); i++) {
		if (rpmi_proto_attr_names[i].attr_id == attr_id)
			return rpmi_proto_attr_names[i].name;
	}

	return "UNKNOWN";
}

/*
 * CHANNEL_CAPABILITY bit definitions (SBI MPXY spec):
 *	[0]	MSI support
 *	[1]	SSE Event support
 *	[2]	Events State support
 *	[3]	Send Message with Response (FID #5) support
 *	[4]	Send Message without Response (FID #6) support
 *	[5]	Get Notifications (FID #7) support
 *	[31:6]	Reserved, must be 0
 */
#define MPXY_CAP_MSI			BIT(0)
#define MPXY_CAP_SSE_EVENT		BIT(1)
#define MPXY_CAP_EVENTS_STATE		BIT(2)
#define MPXY_CAP_SEND_WITH_RESP		BIT(3)
#define MPXY_CAP_SEND_WITHOUT_RESP	BIT(4)
#define MPXY_CAP_GET_NOTIFICATIONS	BIT(5)

struct capability {
	u32		 bit;
	const char	*name;
};

static const struct capability caps[] = {
		{ MPXY_CAP_MSI,			"MSI"			},
		{ MPXY_CAP_SSE_EVENT,		"SSE_EVENT"		},
		{ MPXY_CAP_EVENTS_STATE,	"EVENTS_STATE"		},
		{ MPXY_CAP_SEND_WITH_RESP,	"SEND_WITH_RESP"	},
		{ MPXY_CAP_SEND_WITHOUT_RESP,	"SEND_WITHOUT_RESP"	},
		{ MPXY_CAP_GET_NOTIFICATIONS,	"GET_NOTIFICATIONS"	},
};

static void mpxy_print_capability(u32 val)
{
	bool any = false;
	int i;

	printf("  [0x%02x] %-28s: 0x%08x (", SBI_MPXY_ATTR_CHANNEL_CAPABILITY,
	       mpxy_std_attr_names[SBI_MPXY_ATTR_CHANNEL_CAPABILITY], val);

	if (!val) {
		printf("none)\n");
		return;
	}

	for (i = 0; i < ARRAY_SIZE(caps); i++) {
		if (val & caps[i].bit) {
			if (any)
				printf("|");
			printf("%s", caps[i].name);
			any = true;
		}
	}
	printf(")\n");
}

/* Decode well-known field values for selected standard attributes */
static void mpxy_print_std_attr(u32 attr_id, u32 val)
{
	switch (attr_id) {
	case SBI_MPXY_ATTR_MSG_PROT_ID:
		printf("  [0x%02x] %-28s: 0x%08x (%s)\n", attr_id,
		       mpxy_std_attr_names[attr_id], val,
		       val == SBI_MPXY_MSGPROTO_RPMI_ID ? "RPMI" : "Unknown");
		break;
	case SBI_MPXY_ATTR_MSG_PROT_VER:
		printf("  [0x%02x] %-28s: 0x%08x (v%u.%u)\n", attr_id,
		       mpxy_std_attr_names[attr_id], val,
		       (val >> 16) & 0xffff, val & 0xffff);
		break;
	case SBI_MPXY_ATTR_MSG_MAX_LEN:
		printf("  [0x%02x] %-28s: 0x%08x (%u bytes)\n", attr_id,
		       mpxy_std_attr_names[attr_id], val, val);
		break;
	case SBI_MPXY_ATTR_MSG_SEND_TIMEOUT:
	case SBI_MPXY_ATTR_MSG_COMPLETION_TIMEOUT:
		printf("  [0x%02x] %-28s: 0x%08x (%u ms)\n", attr_id,
		       mpxy_std_attr_names[attr_id], val, val);
		break;
	case SBI_MPXY_ATTR_CHANNEL_CAPABILITY:
		mpxy_print_capability(val);
		break;
	default:
		printf("  [0x%02x] %-28s: 0x%08x\n", attr_id,
		       mpxy_std_attr_names[attr_id], val);
		break;
	}
}

static void mpxy_print_rpmi_attr(u32 attr_id, u32 val)
{
	const char *name = rpmi_proto_attr_name(attr_id);

	switch (attr_id) {
	case 0x80000001: /* SERVICEGROUP_VERSION */
	case 0x80000003: /* IMPLEMENTATION_VER */
		printf("  [0x%08x] %-24s: 0x%08x (v%u.%u)\n", attr_id, name,
		       val, (val >> 16) & 0xffff, val & 0xffff);
		break;
	default:
		printf("  [0x%08x] %-24s: 0x%08x\n", attr_id, name, val);
		break;
	}
}

/**
 * mpxy readattrall <channel_id>
 */
static int do_mpxy_readattr_all(struct cmd_tbl *cmdtp, int flag, int argc,
				char *const argv[])
{
	struct mpxy_channel *chan;
	u32 chan_id, attr_id, attr_val;
	int j, ret;

	if (argc < 2)
		return CMD_RET_USAGE;

	if (cmd_mpxy_probed())
		return CMD_RET_FAILURE;

	chan_id = simple_strtoul(argv[1], NULL, 0);

	chan = sbi_mpxy_find_channel(chan_id);
	if (!chan) {
		printf("Channel 0x%x not found\n", chan_id);
		return CMD_RET_FAILURE;
	}

	/* Standard attributes from cache */
	printf("Channel 0x%x standard attributes:\n", chan_id);
	for (j = 0; j < SBI_MPXY_ATTR_STD_ATTR_MAX_IDX; j++) {
		sbi_mpxy_read_attr(chan, j, &attr_val);
		mpxy_print_std_attr(j, attr_val);
	}

	/* Protocol-specific attributes — stop on first error */
	if (!chan->proto || !chan->proto->readattr)
		return CMD_RET_SUCCESS;

	printf("Channel 0x%x %s protocol attributes:\n",
	       chan_id, chan->proto->name);

	for (attr_id = SBI_MPXY_ATTR_MSGPROTO_ATTR_START; attr_id < SBI_MPXY_ATTR_MSGPROTO_ATTR_END; attr_id++) {
		ret = sbi_mpxy_read_attr(chan, attr_id, &attr_val);
		if (ret)
			break;

		if (chan->proto->proto_id == SBI_MPXY_MSGPROTO_RPMI_ID)
			mpxy_print_rpmi_attr(attr_id, attr_val);
		else
			printf("  [0x%08x] %-24s: 0x%08x\n", attr_id,
			       "UNKNOWN", attr_val);
	}

	return CMD_RET_SUCCESS;
}

/**
 * mpxy writeattr <channel_id> <attr_id> <value>
 */

static int do_mpxy_writeattr(struct cmd_tbl *cmdtp, int flag, int argc,
			     char *const argv[])
{
	struct mpxy_channel *chan;
	u32 chan_id, attr_id, attr_val;
	int ret;

	if (argc < 4)
		return CMD_RET_USAGE;

	if (cmd_mpxy_probed())
		return CMD_RET_FAILURE;

	chan_id  = simple_strtoul(argv[1], NULL, 0);
	attr_id  = simple_strtoul(argv[2], NULL, 0);
	attr_val = simple_strtoul(argv[3], NULL, 0);

	chan = sbi_mpxy_find_channel(chan_id);
	if (!chan) {
		printf("Channel 0x%x not found\n", chan_id);
		return CMD_RET_FAILURE;
	}

	ret = sbi_mpxy_write_attr(chan, attr_id, attr_val);
	if (ret) {
		printf("Write attr 0x%x on channel 0x%x failed (%d)\n",
		       attr_id, chan_id, ret);
		return CMD_RET_FAILURE;
	}

	printf("Channel 0x%x: attr[0x%x] written 0x%x\n",
	       chan_id, attr_id, attr_val);
	return CMD_RET_SUCCESS;
}

/**
 * mpxy send <channel_id> <word0> [word1 ...]
 */
static int do_mpxy_send(struct cmd_tbl *cmdtp, int flag, int argc,
			char *const argv[])
{
	struct mpxy_channel *chan;
	u32 tx[SBI_MPXY_MAX_MSG_WORDS];
	u32 rx[SBI_MPXY_MAX_MSG_WORDS];
	int tx_words, rx_words = SBI_MPXY_MAX_MSG_WORDS;
	u32 chan_id;
	int i, ret;

	if (argc < 3)
		return CMD_RET_USAGE;

	if (cmd_mpxy_probed())
		return CMD_RET_FAILURE;

	chan_id  = simple_strtoul(argv[1], NULL, 0);
	tx_words = argc - 2;

	if (tx_words > SBI_MPXY_MAX_MSG_WORDS) {
		printf("Too many words (max %d)\n", SBI_MPXY_MAX_MSG_WORDS);
		return CMD_RET_FAILURE;
	}

	for (i = 0; i < tx_words; i++)
		tx[i] = simple_strtoul(argv[2 + i], NULL, 0);

	chan = sbi_mpxy_find_channel(chan_id);
	if (!chan) {
		printf("Channel 0x%x not found\n", chan_id);
		return CMD_RET_FAILURE;
	}

	ret = sbi_mpxy_send(chan, tx, tx_words, rx, &rx_words);
	if (ret) {
		printf("Send on channel 0x%x failed (%d)\n", chan_id, ret);
		return CMD_RET_FAILURE;
	}

	printf("Response (%d word(s)):\n", rx_words);
	for (i = 0; i < rx_words; i++)
		printf("  [%2d] 0x%08x\n", i, rx[i]);

	return CMD_RET_SUCCESS;
}

/**
 * Subcommand table and top-level dispatch
 */
static struct cmd_tbl cmd_mpxy_sub[] = {
	U_BOOT_CMD_MKENT(list,		1,		0,	do_mpxy_list,		"",	""),
	U_BOOT_CMD_MKENT(readattr,	3,		0,	do_mpxy_readattr,	"",	""),
	U_BOOT_CMD_MKENT(readattrall,	2,		0,	do_mpxy_readattr_all,	"",	""),
	U_BOOT_CMD_MKENT(writeattr,	4,		0,	do_mpxy_writeattr,	"",	""),
	U_BOOT_CMD_MKENT(send,	CONFIG_SYS_MAXARGS,	0,	do_mpxy_send,		"",	""),
};

static int do_mpxy(struct cmd_tbl *cmdtp, int flag, int argc,
		   char *const argv[])
{
	struct cmd_tbl *c;

	if (argc < 2)
		return CMD_RET_USAGE;

	c = find_cmd_tbl(argv[1], cmd_mpxy_sub, ARRAY_SIZE(cmd_mpxy_sub));
	if (!c)
		return CMD_RET_USAGE;

	return c->cmd(cmdtp, flag, argc - 1, argv + 1);
}

U_BOOT_CMD(mpxy, CONFIG_SYS_MAXARGS, 0, do_mpxy,
	   "SBI MPXY channel debug commands",
	   "list                              - list discovered channels\n"
	   "mpxy readattr    <chan> <attr>         - read one attribute\n"
	   "mpxy readattrall <chan>                - read all attributes\n"
	   "mpxy writeattr   <chan> <attr> <val>   - write an attribute\n"
	   "mpxy send        <chan> <msg_id> [payload_word payload_word ... payload_word]  - send raw message words\n");
