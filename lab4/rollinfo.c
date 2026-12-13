#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/atomic.h>
#include <linux/jiffies.h>

#define ROLL "bsai24077"

static char *greeting = "hello";
module_param(greeting, charp, 0444);
MODULE_PARM_DESC(greeting, "text shown in /proc/" ROLL);

static atomic_t reads = ATOMIC_INIT(0);
static unsigned long loaded_at;
static struct proc_dir_entry *entry;

static int rollinfo_show(struct seq_file *m, void *v)
{
    seq_printf(m, "roll: %s\n", ROLL);
    seq_printf(m, "greeting: %s\n", greeting);
    seq_printf(m, "reads: %d\n", atomic_inc_return(&reads));
    seq_printf(m, "loaded for: %lu s\n", (jiffies - loaded_at) / HZ);
    return 0;
}

static int rollinfo_open(struct inode *inode, struct file *file)
{
    return single_open(file, rollinfo_show, NULL);
}

static ssize_t rollinfo_write(struct file *file, const char __user *buf, size_t len, loff_t *off)
{
    char text[16];
    size_t n = min(len, sizeof(text) - 1);

    if (copy_from_user(text, buf, n))
        return -EFAULT;
    text[n] = '\0';

    /* echo adds a newline, so compare only the first 5 bytes */
    if (strncmp(text, "reset", 5) != 0)
        return -EINVAL;
    atomic_set(&reads, 0);
    pr_info("rollinfo: counter reset\n");
    return len;
}

static const struct proc_ops rollinfo_ops = {
    .proc_open = rollinfo_open,
    .proc_read = seq_read,
    .proc_lseek = seq_lseek,
    .proc_release = single_release,
    .proc_write = rollinfo_write,
};

static int __init rollinfo_init(void)
{
    loaded_at = jiffies;
    entry = proc_create(ROLL, 0666, NULL, &rollinfo_ops);
    if (entry == NULL)
        return -ENOMEM;
    pr_info("rollinfo: loaded by %s, greeting '%s'\n", ROLL, greeting);
    return 0;
}

static void __exit rollinfo_exit(void)
{
    proc_remove(entry);
    pr_info("rollinfo: unloaded after %d reads\n", atomic_read(&reads));
}

module_init(rollinfo_init);
module_exit(rollinfo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR(ROLL);
MODULE_DESCRIPTION("OS lab mini-Linux: /proc/" ROLL);
