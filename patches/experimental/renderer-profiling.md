# Experimental Renderer and Profiling Improvements

SDK revision: 678f3ff20ef4229b2653410da7e8328973b2f081

## Changes

- CPU critical-path profiling.
- Shader constant dirty tracking.
- GPU submission and synchronization instrumentation.
- Renderer resource-management improvements.

## Files

- renderer-profiling.patch: SDK-side changes.
- renderer-app.patch: Application-side renderer changes.

These patches are development snapshots. The SDK patch
overlaps sdk-current.patch and must not be blindly stacked
on top of it.

Clean application checks passed. A complete clean build
of this published patch combination remains unverified.

No game assets, generated game sources, executables,
or personal save data are included.
