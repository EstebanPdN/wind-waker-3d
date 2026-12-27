/*
 * pc_gpu_opts.h - renderer options of the game tree.
 *
 * Depth of field (drawDepth) is on unless the player turns it off (port/settings.hpp). The GPU group markers are for desktop profilers and compile to
 * nothing; the 3DS profiler has its own markers (Source/platforms/3ds/runtime).
 */
#ifndef PC_GPU_OPTS_H
#define PC_GPU_OPTS_H

#ifdef __cplusplus
extern "C" {
#endif

int pc_dof_enabled(void);

enum { pc_gpu_groups_level = 0 };
static inline void pc_gpu_group(const char* name) {
    (void)name;
}
static inline void pc_gpu_group_packet(const void* packet) {
    (void)packet;
}

#ifdef __cplusplus
}
#endif

#endif /* PC_GPU_OPTS_H */
