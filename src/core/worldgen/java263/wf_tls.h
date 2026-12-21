#pragma once
/* Thread-local storage for the native Java 263 port.
 *
 * The port originally used file-scope globals for noise, density, aquifer,
 * carver and lookup state (single-threaded by contract).  Java search is now
 * parallelised by running one independent shaed tree/seed context per worker
 * thread; every mutable global must therefore be thread-local.  Shared tables
 * (biome RTree data, sin/terrain/noise constant tables) stay read-only.
 */
#if defined(_MSC_VER)
#define WF_J263_TLS __declspec(thread)
#elif defined(__cplusplus)
#define WF_J263_TLS thread_local
#else
#define WF_J263_TLS _Thread_local
#endif
