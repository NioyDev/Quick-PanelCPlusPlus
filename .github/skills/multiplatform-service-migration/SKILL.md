---
name: multiplatform-service-migration
description: Migrate a Quick Panel module into local IPC services with Windows and Linux backends.
---

# Multiplatform service migration

When migrating any module into the local microservice architecture:

1. Implement the service and its platform backend for **both Windows and Linux** in the same change. Keep IPC, message types, business rules, and the UI proxy platform-neutral. Select platform backends in CMake; native APIs and headers belong only under the matching `platform/windows/` or `platform/linux/` directory.
2. Prefer Qt APIs when they fully cover behavior already used by the module. Use a native backend only for concrete functionality Qt does not provide or cannot support on the target platform. Record the capability gap and the Linux APIs/dependencies in the platform README.
3. Keep Linux implementation and CMake selection complete, but during the current Windows-only development phase **do not configure, build, run, or test on Linux**. Validate changes by building and testing on Windows only; report that Linux was not validated.
4. During migration, preserve the legacy implementation until the Windows service path is built and its IPC lifecycle is verified. Once proven, remove the obsolete in-process implementation, factories, CMake branches, and transition toggle; reuse shared backend code where practical.
5. Keep the service headless (`QCoreApplication`), use `QLocalServer`/`QLocalSocket` framing from `ipc_common`, validate protocol versions and request inputs, and perform potentially blocking hardware work away from the UI thread.
6. Add the service executable to the shared runtime output directory and ensure the UI supervises its startup, reconnection, bounded restart, and shutdown lifecycle.
