// QEMU 7.x linux-user, one guest thread: counts the guest instructions between the bench's markers (bench_begin and
// bench_end, around each process call) and reports the average and the largest, and which call that was. An optional
// third argument skip=N leaves the first N calls out. From Reverie's tools/.
#include <qemu-plugin.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
static uint64_t count, start, sum, max, maxAt, blocks;
static uint64_t begin_pc, end_pc, skip;

static void capture(unsigned int cpu, void *user)
{
    (void)cpu;
    if (user == &start) {
        start = count;
    } else {
        const uint64_t cost = count - start;
        if (skip) { --skip; return; } // the first calls, where a patch's values arrive, left out when asked
        sum += cost;
        if (cost > max) max = cost, maxAt = blocks;
        ++blocks;
    }
}

static void translate(qemu_plugin_id_t id, struct qemu_plugin_tb *tb)
{
    (void)id;
    const size_t n = qemu_plugin_tb_n_insns(tb);
    for (size_t i = 0; i < n; ++i) {
        struct qemu_plugin_insn *insn = qemu_plugin_tb_get_insn(tb, i);
        const uint64_t addr = qemu_plugin_insn_vaddr(insn);
        if (addr == begin_pc || addr == end_pc)
            qemu_plugin_register_vcpu_insn_exec_cb(insn, capture, QEMU_PLUGIN_CB_NO_REGS,
                                                  addr == begin_pc ? &start : NULL);
        qemu_plugin_register_vcpu_insn_exec_inline(insn, QEMU_PLUGIN_INLINE_ADD_U64, &count, 1);
    }
}

static void report(qemu_plugin_id_t id, void *user)
{
    (void)id;
    (void)user;
    if (blocks)
        fprintf(stderr, "Guest instructions per process call: average %.1f, max %" PRIu64 " (%" PRIu64 " blocks; the largest is call %" PRIu64 ")\n",
                (double)sum / blocks, max, blocks, maxAt);
}

QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info, int argc, char **argv)
{
    (void)info;
    if (argc < 2 || argc > 3 || strncmp(argv[0], "begin=", 6) || strncmp(argv[1], "end=", 4)) return -1;
    if (argc == 3) {
        if (strncmp(argv[2], "skip=", 5)) return -1;
        skip = strtoull(argv[2] + 5, NULL, 10);
    }
    begin_pc = strtoull(argv[0] + 6, NULL, 16);
    end_pc = strtoull(argv[1] + 4, NULL, 16);
    if (!begin_pc || !end_pc || begin_pc == end_pc) return -1;
    qemu_plugin_register_vcpu_tb_trans_cb(id, translate);
    qemu_plugin_register_atexit_cb(id, report, NULL);
    return 0;
}
