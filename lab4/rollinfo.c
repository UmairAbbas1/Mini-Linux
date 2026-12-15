/*
 * =========================================================================
 *  rollinfo.c - my kernel module (Lab 4)                     bsai24077
 * =========================================================================
 *
 *  WHAT IT IS
 *    Code that runs INSIDE the kernel (kernel space), not as a normal
 *    program (user space). It is loaded while the system runs (insmod, or
 *    my init with finit_module) and removed again (rmmod).
 *    A bug here can crash the whole machine: only load it inside QEMU.
 *
 *  WHAT IT DOES
 *    It creates the file /proc/bsai24077. That file is not stored anywhere:
 *    every read calls rollinfo_show() below, which makes the text now:
 *        roll: bsai24077
 *        greeting: salaam        <- module parameter (from /etc/modules)
 *        reads: 1                <- counts every read (atomic_t)
 *        loaded for: 1 s         <- from jiffies
 *    Writing "reset" sets the counter to 0. Anything else -> EINVAL
 *    ("Invalid argument").
 *
 *  KERNEL SPACE RULES (viva!)
 *    - No C library here: printf and malloc do not exist in the kernel.
 *      pr_info writes to the kernel log (dmesg); kmalloc / kfree give memory.
 *    - Never touch a user pointer directly: use copy_from_user.
 *    - Many processes on many CPUs can run this code AT THE SAME TIME:
 *      shared counters must be atomic_t.
 *    - Every function is "static": visible only inside this file, so it
 *      can never clash with a kernel name.
 *
 *  BUILD: "make" in lab4/ runs   make -C ../linux-6.18.62 M=$PWD modules
 *    The one-line file Kbuild (obj-m := rollinfo.o) says: build rollinfo.o
 *    into a module (m), and the result is rollinfo.ko.
 *    It must be built against MY kernel: modinfo rollinfo.ko shows
 *    vermagic 6.18.62-bsai24077 mod_unload. Another kernel refuses it with
 *    "invalid module format", because structures and options may differ.
 *
 *  HOW TO CHANGE IT IN THE EVAL
 *    Ctrl+F "EVAL" - each box (M1 ... M11) was tested in QEMU. Then:
 *      make  ->  boot  ->  test inside QEMU with:
 *        cat /proc/bsai24077                      read it
 *        rmmod rollinfo                           unload
 *        insmod /lib/modules/rollinfo.ko greeting=hi    load again
 *        dmesg | grep rollinfo                    the kernel log
 *    Undo afterwards: unzip the zip again (or: git checkout lab4/)
 *    Check on your laptop:  modinfo rollinfo.ko   (shows every parameter)
 *    NEVER insmod on your laptop, only inside QEMU.
 * =========================================================================
 */
#include <linux/module.h>      /* module_init, module_param, MODULE_LICENSE, ... */
#include <linux/proc_fs.h>     /* proc_create, proc_remove, struct proc_ops */
#include <linux/seq_file.h>    /* seq_printf, single_open, seq_read, ... */
#include <linux/uaccess.h>     /* copy_from_user */
#include <linux/atomic.h>      /* atomic_t, atomic_inc_return, atomic_set */
#include <linux/jiffies.h>     /* jiffies, HZ */

#define ROLL "bsai24077"       /* the /proc file name and MODULE_AUTHOR */

/*
 * A MODULE PARAMETER: insmod rollinfo.ko greeting=salaam
 *   charp = "char pointer" (a text). "hello" is used if none is given.
 *   0444  = permissions of /sys/module/rollinfo/parameters/greeting:
 *           read-only for everyone (cat it, but not change it).
 *   MODULE_PARM_DESC = the help text "modinfo rollinfo.ko" shows.
 *
 * ---- EVAL CHANGE M8: a second parameter, the counter's start value --------
 *  Add below MODULE_PARM_DESC:
 *      static int start = 0;
 *      module_param(start, int, 0444);
 *      MODULE_PARM_DESC(start, "first value of the read counter");
 *  and in rollinfo_init(), after  loaded_at = jiffies;  add:
 *      atomic_set(&reads, start);
 *  Test: rmmod rollinfo; insmod /lib/modules/rollinfo.ko start=100
 *        grep reads /proc/bsai24077   ->  reads: 101
 *        (on the laptop, modinfo rollinfo.ko now shows 2 "parm:" lines)
 *
 * ---- EVAL CHANGE M9: change the greeting WHILE the module is loaded -------
 *  Change 0444 to 0644 (owner may write):
 *      module_param(greeting, charp, 0644);
 *  Test: echo hi > /sys/module/rollinfo/parameters/greeting
 *        grep greeting /proc/bsai24077   ->  greeting: hi
 * ---------------------------------------------------------------------------
 */
static char *greeting = "hello";
module_param(greeting, charp, 0444);
MODULE_PARM_DESC(greeting, "text shown in /proc/" ROLL);

/*
 * reads:     the read counter. atomic_t, NOT int: two readers on two CPUs
 *            doing count++ (load, add, store) can both load the same value,
 *            and one increase is lost. atomic_inc_return() does the whole
 *            +1 in one step that cannot be split.
 * loaded_at: the value of jiffies when the module was loaded. jiffies
 *            counts timer ticks since boot; HZ ticks = 1 second (HZ is 250
 *            in my kernel). So seconds = (jiffies - loaded_at) / HZ.
 * entry:     the /proc file, kept so the exit function can remove it.
 *
 * ---- EVAL CHANGE M6: also count the writes ---------------------------------
 *  Add here:                static atomic_t writes = ATOMIC_INIT(0);
 *  in rollinfo_write(), after  text[n] = '\0';  add:   atomic_inc(&writes);
 *  in rollinfo_show() add:
 *      seq_printf(m, "writes: %d\n", atomic_read(&writes));
 *  Test: echo reset > /proc/bsai24077; cat /proc/bsai24077  ->  writes: 1
 * ---------------------------------------------------------------------------
 */
static atomic_t reads = ATOMIC_INIT(0);
static unsigned long loaded_at;
static struct proc_dir_entry *entry;

/*
 * rollinfo_show: makes the text of /proc/bsai24077 (runs on every read).
 *   seq_printf works like the normal printf, but into the seq_file buffer
 *   that the reader then gets.
 *   atomic_inc_return(&reads): +1 and give back the NEW value, in one step,
 *   so every reader gets its own number (1, 2, 3, ...).
 *   Why exactly +1 per cat? With single_open, show() runs once per
 *   open + read; the rest of the read comes from the buffer.
 *   return 0 = success.
 *
 * ---- EVAL CHANGE M1: add one more line (for example HZ) -------------------
 *  After the "loaded for" line add:
 *      seq_printf(m, "HZ: %d\n", HZ);
 *  Test: cat /proc/bsai24077   ->  HZ: 250
 *
 * ---- EVAL CHANGE M2: time in milliseconds ---------------------------------
 *      seq_printf(m, "loaded for: %u ms\n", jiffies_to_msecs(jiffies - loaded_at));
 *  Test: ->  loaded for: 1228 ms
 *
 * ---- EVAL CHANGE M3: show WHO is reading (name and PID) -------------------
 *  Add at the top:   #include <linux/sched.h>
 *  and here:
 *      seq_printf(m, "reader: %s (PID %d)\n", current->comm, current->pid);
 *  "current" = the process that is running this kernel code right now
 *  (its task_struct): comm = its name, pid = its PID.
 *  Test: cat /proc/bsai24077   ->  reader: cat (PID 27)
 *
 * ---- EVAL CHANGE M4: write a kernel log line on every read ----------------
 *      pr_info("rollinfo: read by %s (PID %d)\n", current->comm, current->pid);
 *  (needs <linux/sched.h> like M3)
 *  Test: cat /proc/bsai24077; dmesg | grep 'read by'
 * ---------------------------------------------------------------------------
 */
static int rollinfo_show(struct seq_file *m, void *v)
{
    seq_printf(m, "roll: %s\n", ROLL);
    seq_printf(m, "greeting: %s\n", greeting);
    seq_printf(m, "reads: %d\n", atomic_inc_return(&reads));
    seq_printf(m, "loaded for: %lu s\n", (jiffies - loaded_at) / HZ);
    return 0;
}

/*
 * rollinfo_open: called when a program opens the file. single_open() ties
 * the file to rollinfo_show(): the whole text is made in one go.
 */
static int rollinfo_open(struct inode *inode, struct file *file)
{
    return single_open(file, rollinfo_show, NULL);
}

/*
 * rollinfo_write: called for   echo reset > /proc/bsai24077
 *   buf is a USER pointer (memory of the echo process). The kernel must
 *   never use it directly: it could be wrong or even point into the
 *   kernel. copy_from_user() checks it and copies safely; it returns the
 *   number of bytes it could NOT copy, so non-zero -> -EFAULT ("Bad address").
 *   text[16]: at most 15 bytes are copied, then '\0' ends the string, so
 *   a long write can never overflow kernel memory.
 *   echo adds a newline: "reset\n". So compare only the first 5 bytes.
 *   Return values: len = "all bytes taken" (success); -EINVAL makes the
 *   shell print "write error: Invalid argument" and echo returns 1.
 *
 * ---- EVAL CHANGE M5: writing a NUMBER sets the counter --------------------
 *  After  text[n] = '\0';  add:
 *      int value;
 *      if (kstrtoint(text, 10, &value) == 0) {
 *          atomic_set(&reads, value);
 *          pr_info("rollinfo: counter set to %d\n", value);
 *          return len;
 *      }
 *  (kstrtoint = the kernel's atoi; it accepts the newline; 0 = success)
 *  Test: echo 7 > /proc/bsai24077; grep reads /proc/bsai24077  ->  reads: 8
 *
 * ---- EVAL CHANGE M7: remember a message: echo 'msg salam' > ... ----------
 *  Add next to "reads":     static char last[16] = "none";
 *  after  text[n] = '\0';  add:
 *      if (strncmp(text, "msg ", 4) == 0) {
 *          text[strcspn(text, "\n")] = '\0';
 *          strscpy(last, text + 4, sizeof(last));
 *          return len;
 *      }
 *  in rollinfo_show() add:   seq_printf(m, "last: %s\n", last);
 *  (strscpy = safe string copy of the kernel, it always ends with '\0')
 *  Test: echo 'msg salam' > /proc/bsai24077; grep last /proc/bsai24077
 *        ->  last: salam
 *
 * ---- EVAL CHANGE M10: make the file READ-ONLY -----------------------------
 *  1. in proc_create() below: 0666 -> 0444
 *  2. delete the line  .proc_write = rollinfo_write,
 *  3. delete this whole function (or -Werror stops: "defined but not used")
 *  Test: echo reset > /proc/bsai24077  ->  write error: Input/output error
 *  (root ignores the 0444 mode, so what really refuses is the missing
 *  write function: the kernel answers EIO.) ls -l shows -r--r--r--.
 * ---------------------------------------------------------------------------
 */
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

/*
 * The file's operations: which function runs for open, read, seek, close
 * and write. seq_read / seq_lseek / single_release are ready-made helpers
 * from seq_file. const: the table never changes.
 */
static const struct proc_ops rollinfo_ops = {
    .proc_open = rollinfo_open,
    .proc_read = seq_read,
    .proc_lseek = seq_lseek,
    .proc_release = single_release,
    .proc_write = rollinfo_write,
};

/*
 * rollinfo_init: runs when the module is LOADED (insmod / finit_module).
 *   proc_create(name, mode, parent, ops):
 *     name   = "bsai24077"  ->  /proc/bsai24077
 *     0666   = everyone may read and write it
 *     NULL   = directly in /proc (no sub-folder)
 *   It returns NULL on failure -> return -ENOMEM: the load fails and the
 *   module is not kept. return 0 = loaded fine.
 *   __init: this function is thrown away from memory after loading.
 *
 * ---- EVAL CHANGE M11: use kernel memory (kmalloc / kfree) -----------------
 *  Add at the top:   #include <linux/slab.h>
 *  Add next to "entry":    static char *note;
 *  Here, BEFORE proc_create:
 *      note = kmalloc(64, GFP_KERNEL);
 *      if (note == NULL)
 *          return -ENOMEM;
 *      snprintf(note, 64, "%s says %s", ROLL, greeting);
 *  If proc_create then fails, give it back first:
 *      if (entry == NULL) {
 *          kfree(note);
 *          return -ENOMEM;
 *      }
 *  In rollinfo_exit() after proc_remove(entry);  add:   kfree(note);
 *  In rollinfo_show() add:   seq_printf(m, "note: %s\n", note);
 *  GFP_KERNEL = normal allocation, may wait for free memory.
 *  Forgetting kfree = a memory leak in the kernel (nobody frees it later).
 *  Test: cat /proc/bsai24077   ->  note: bsai24077 says salaam
 * ---------------------------------------------------------------------------
 */
static int __init rollinfo_init(void)
{
    loaded_at = jiffies;
    entry = proc_create(ROLL, 0666, NULL, &rollinfo_ops);
    if (entry == NULL)
        return -ENOMEM;
    pr_info("rollinfo: loaded by %s, greeting '%s'\n", ROLL, greeting);
    return 0;
}

/*
 * rollinfo_exit: runs when the module is UNLOADED (rmmod rollinfo).
 *   proc_remove() MUST come first: if the file stayed after the module's
 *   code is gone, the next cat would jump into freed memory and crash the
 *   kernel. (rmmod works only because the kernel has MODULE_UNLOAD.)
 *   __exit: only needed for unloading.
 */
static void __exit rollinfo_exit(void)
{
    proc_remove(entry);
    pr_info("rollinfo: unloaded after %d reads\n", atomic_read(&reads));
}

/* tell the kernel which functions are the load and unload functions */
module_init(rollinfo_init);
module_exit(rollinfo_exit);

/*
 * GPL: without a license the build warns, the kernel is "tainted", and the
 * GPL-only kernel functions cannot be used. AUTHOR and DESCRIPTION are
 * shown by modinfo.
 */
MODULE_LICENSE("GPL");
MODULE_AUTHOR(ROLL);
MODULE_DESCRIPTION("OS lab mini-Linux: /proc/" ROLL);
