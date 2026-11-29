/*
 * NierFramework public C API.
 *
 * Stable ABI for native plugins. Rules:
 *  - Plain C, no C++ types across the boundary.
 *  - Only append to structs/function tables; never reorder or remove.
 *  - Bump NIERFW_API_VERSION_MINOR on additions, MAJOR on breaking changes.
 *
 * Step 1: version info only. The function table is filled in later phases.
 */
#ifndef NIERFRAMEWORK_API_H
#define NIERFRAMEWORK_API_H

#ifdef __cplusplus
extern "C" {
#endif

#define NIERFW_API_VERSION_MAJOR 0
#define NIERFW_API_VERSION_MINOR 1

#ifdef __cplusplus
}
#endif

#endif /* NIERFRAMEWORK_API_H */
