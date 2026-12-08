// SPDX-License-Identifier: GPL-2.0
/*
 * lime-oc: EPSS LUT inspector for SM6115 (Redmi 9T / lime).
 *
 * The CPU frequency table on this SoC comes from the "qcom,cpufreq-hw" LUT
 * stored in the EPSS hardware, so this module exposes the raw rows for
 * inspection (read-only by default) and allows an explicit write-back test
 * to determine whether the LUT is writable from the AP.
 *
 * THIS IS A DIAGNOSTIC / EXPERIMENTAL MODULE.  Writing LUT values may hang
 * or damage the device.  Do not enable writes unless you know what you are
 * doing.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/io.h>
#include <linux/device.h>
#include <linux/sysfs.h>
#include <linux/errno.h>
#include <linux/seq_file.h>
#include <linux/delay.h>

#define LUT_MAX_ENTRIES 40
#define LUT_ROW_SIZE    32
#define REG_FREQ_LUT    0x110
#define REG_VOLT_LUT    0x114
#define REG_PERF_STATE  0x920

#define FD0_PHYS 0x0f521000
#define FD1_PHYS 0x0f523000

static void __iomem *fd[2];
static struct kobject *lime_oc_kobj;

#define LUT_SRC(v)     (((v) >> 30) & 0x3)
#define LUT_LVAL(v)    ((v) & 0xff)
#define LUT_CORE(v)    (((v) >> 16) & 0x7)
#define LUT_VOLT(v)    ((v) & 0xfff)

static ssize_t lut_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	int dom, i;
	ssize_t off = 0;
	u32 f, v;

	for (dom = 0; dom < 2; dom++) {
		off += sysfs_emit_at(buf, off, "domain%d base=0x%08x\n", dom,
				     dom ? FD1_PHYS : FD0_PHYS);
		for (i = 0; i < 12; i++) {
			int w;
			u32 wv[8];

			for (w = 0; w < 8; w++)
				wv[w] = readl_relaxed(fd[dom] + REG_FREQ_LUT +
						      i * LUT_ROW_SIZE + w * 4);
			off += sysfs_emit_at(buf, off,
					     "  [%02d] %08x %08x %08x %08x %08x %08x %08x %08x\n",
					     i, wv[0], wv[1], wv[2], wv[3], wv[4],
					     wv[5], wv[6], wv[7]);
		}
		off += sysfs_emit_at(buf, off, "  (valid rows: %d)\n", i);
	}
	return off;
}
static struct kobj_attribute lut_attr = __ATTR(lut, 0444, lut_show, NULL);

/* Write back the current value of every LUT row and verify read-back.  If
 * all rows read back unchanged the LUT register block is writable. */
static char wtest_result[256];
static ssize_t wtest_store(struct kobject *k, struct kobj_attribute *a,
			   const char *buf, size_t len)
{
	int dom, i, changed = 0, total = 0;
	u32 f, v;
	char tmp[256] = "";

	for (dom = 0; dom < 2; dom++) {
		for (i = 0; i < LUT_MAX_ENTRIES; i++) {
			f = readl_relaxed(fd[dom] + REG_FREQ_LUT + i * LUT_ROW_SIZE);
			v = readl_relaxed(fd[dom] + REG_VOLT_LUT + i * LUT_ROW_SIZE);
			if (f == 0xffffffff && v == 0xffffffff)
				break;
			writel_relaxed(f, fd[dom] + REG_FREQ_LUT + i * LUT_ROW_SIZE);
			writel_relaxed(v, fd[dom] + REG_VOLT_LUT + i * LUT_ROW_SIZE);
			wmb();
			if (readl_relaxed(fd[dom] + REG_FREQ_LUT + i * LUT_ROW_SIZE) != f ||
			    readl_relaxed(fd[dom] + REG_VOLT_LUT + i * LUT_ROW_SIZE) != v)
				changed++;
			total++;
		}
	}
	snprintf(tmp, sizeof(tmp), "writeback: %d/%d rows changed (0 = writable)\n",
		 changed, total);
	strscpy(wtest_result, tmp, sizeof(wtest_result));
	pr_info("lime-oc: %s", wtest_result);
	return len;
}
static ssize_t wtest_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sysfs_emit(buf, "%s", wtest_result);
}
static struct kobj_attribute wtest_attr =
	__ATTR(wtest, 0600, wtest_show, wtest_store);

/* Read/write the current perf-state selector of either domain (DANGEROUS for
 * writes: it selects the LUT row used for the CPU clock).  Value format:
 * "dom index" */
static ssize_t pstate_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sysfs_emit(buf, "dom0=%u dom1=%u\n",
			  readl_relaxed(fd[0] + REG_PERF_STATE),
			  readl_relaxed(fd[1] + REG_PERF_STATE));
}
static ssize_t pstate_store(struct kobject *k, struct kobj_attribute *a,
			    const char *buf, size_t len)
{
	unsigned int dom, idx;
	if (sscanf(buf, "%u %u", &dom, &idx) != 2 || dom > 1)
		return -EINVAL;
	writel_relaxed(idx, fd[dom] + REG_PERF_STATE);
	wmb();
	pr_info("lime-oc: wrote perf_state dom%u=%u\n", dom, idx);
	return len;
}
static struct kobj_attribute pstate_attr =
	__ATTR(perf_state, 0600, pstate_show, pstate_store);


/* --- experimental LUT write support ------------------------------------ */
#define SNAP_ROWS 8
static u32 snap_f[2][SNAP_ROWS], snap_v[2][SNAP_ROWS];

static ssize_t write_row_store(struct kobject *k, struct kobj_attribute *a,
			       const char *buf, size_t len)
{
	unsigned int dom, idx;
	unsigned long f, v;
	int i;

	if (sscanf(buf, "%u %u %lx %lx", &dom, &idx, &f, &v) != 4 || dom > 1)
		return -EINVAL;
	if (idx < 8 || idx >= 8 + SNAP_ROWS)
		return -EINVAL;

	writel_relaxed((u32)f, fd[dom] + REG_FREQ_LUT + idx * LUT_ROW_SIZE);
	writel_relaxed((u32)v, fd[dom] + REG_VOLT_LUT + idx * LUT_ROW_SIZE);
	wmb();
	for (i = 0; i < 1000; i++)
		udelay(1);
	pr_info("lime-oc: wrote dom%u row%u freq=0x%08lx volt=0x%08lx\n",
		dom, idx, f, v);
	return len;
}
static ssize_t row_read_helper(char *buf, unsigned int dom, unsigned int idx)
{
	u32 f = readl_relaxed(fd[dom] + REG_FREQ_LUT + idx * LUT_ROW_SIZE);
	u32 v = readl_relaxed(fd[dom] + REG_VOLT_LUT + idx * LUT_ROW_SIZE);

	return sysfs_emit(buf, "dom%u[%u] freq=0x%08x volt=0x%08x src=%u lval=%u core=%u freq=%u kHz volt_bits=0x%03x idx_field=0x%02x hi=0x%02x\n",
			  dom, idx, f, v, LUT_SRC(f), LUT_LVAL(f), LUT_CORE(f),
			  LUT_SRC(f) ? 19200 * LUT_LVAL(f) : 0,
			  v & 0xfff, (v >> 16) & 0xff, (v >> 24) & 0xff);
}
/* last written row reporting */
static char last_row[256] = "none\n";
static ssize_t last_row_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sysfs_emit(buf, "%s", last_row);
}
static ssize_t last_row_store(struct kobject *k, struct kobj_attribute *a,
			      const char *buf, size_t len)
{
	unsigned int dom, idx;
	int n = sscanf(buf, "%u %u", &dom, &idx);

	if (n < 1 || dom > 1)
		return -EINVAL;
	if (n == 1)
		idx = 0;
	row_read_helper(last_row, dom, idx);
	return len;
}
static ssize_t restore_store(struct kobject *k, struct kobj_attribute *a,
			     const char *buf, size_t len)
{
	int dom, i;

	for (dom = 0; dom < 2; dom++) {
		for (i = 0; i < SNAP_ROWS; i++) {
			writel_relaxed(snap_f[dom][i],
				       fd[dom] + REG_FREQ_LUT + (8 + i) * LUT_ROW_SIZE);
			writel_relaxed(snap_v[dom][i],
				       fd[dom] + REG_VOLT_LUT + (8 + i) * LUT_ROW_SIZE);
		}
	}
	wmb();
	pr_info("lime-oc: restored original rows 8..15\n");
	return len;
}
static ssize_t dstate_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sysfs_emit(buf, "domain_state dom0=0x%08x dom1=0x%08x\n",
			  readl_relaxed(fd[0] + 0x20),
			  readl_relaxed(fd[1] + 0x20));
}
static char poke_result[256];
static ssize_t poke_store(struct kobject *k, struct kobj_attribute *a,
			  const char *buf, size_t len)
{
	unsigned int dom;
	unsigned long off, val;

	if (sscanf(buf, "%u %lx %lx", &dom, &off, &val) != 3 || dom > 1)
		return -EINVAL;
	if (off & 3)
		return -EINVAL;
	writel_relaxed((u32)val, fd[dom] + off);
	wmb();
	udelay(10);
	snprintf(poke_result, sizeof(poke_result),
		 "dom%u off=0x%lx wrote=0x%lx read=0x%08x\n",
		 dom, off, val, readl_relaxed(fd[dom] + off));
	pr_info("lime-oc: %s", poke_result);
	return len;
}
static ssize_t poke_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sysfs_emit(buf, "%s", poke_result);
}
static struct kobj_attribute poke_attr =
	__ATTR(poke, 0600, poke_show, poke_store);
static struct kobj_attribute write_row_attr =
	__ATTR(write_row, 0600, NULL, write_row_store);
static struct kobj_attribute row_attr =
	__ATTR(row, 0600, last_row_show, last_row_store);
static struct kobj_attribute restore_attr =
	__ATTR(restore, 0200, NULL, restore_store);
static struct kobj_attribute dstate_attr =
	__ATTR(domain_state, 0444, dstate_show, NULL);

static struct attribute *lime_oc_attrs[] = {
	&lut_attr.attr,
	&wtest_attr.attr,
	&poke_attr.attr,
	&write_row_attr.attr,
	&row_attr.attr,
	&restore_attr.attr,
	&dstate_attr.attr,
	&pstate_attr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(lime_oc);

static int __init lime_oc_init(void)
{
	fd[0] = ioremap(FD0_PHYS, 0x1000);
	fd[1] = ioremap(FD1_PHYS, 0x1000);
	if (!fd[0] || !fd[1])
		return -ENOMEM;
	for (int d = 0; d < 2; d++) {
		for (int i = 0; i < SNAP_ROWS; i++) {
			snap_f[d][i] = readl_relaxed(fd[d] + REG_FREQ_LUT +
						     (8 + i) * LUT_ROW_SIZE);
			snap_v[d][i] = readl_relaxed(fd[d] + REG_VOLT_LUT +
						     (8 + i) * LUT_ROW_SIZE);
		}
	}
	lime_oc_kobj = kobject_create_and_add("lime_oc", kernel_kobj);
	if (!lime_oc_kobj)
		return -ENOMEM;
	if (sysfs_create_groups(lime_oc_kobj, lime_oc_groups))
		return -ENOMEM;
	pr_info("lime-oc: loaded, LUT dump at /sys/kernel/lime_oc/ (see module source for lut)\n");
	return 0;
}

static void __exit lime_oc_exit(void)
{
	sysfs_remove_groups(lime_oc_kobj, lime_oc_groups);
	kobject_put(lime_oc_kobj);
	iounmap(fd[0]);
	iounmap(fd[1]);
}

module_init(lime_oc_init);
module_exit(lime_oc_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("SM6115 EPSS LUT inspector for lime overclock experiments");
