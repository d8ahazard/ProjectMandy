XValkyrie adapter - source supplied, runtime not yet qualified

The canonical XValkyrie checkout has NOT been modified. This folder supplies
an original generic host loader, not a game-specific renderer modification.

To integrate into a reviewed, stopped-title host checkout:
1. Copy project_mandy_host_loader.hpp into src/runtime/common/.
2. git apply --check <ProjectMandy>/adapters/xvalkyrie/startup.patch
3. Apply that patch, build and qualify the host normally.
4. Set XV_HOST_DLLS to absolute DLL paths separated by semicolons, with the
   separately installed ScriptHook core first, then ProjectMandyHost.dll.
   This lets the core validate the original mapped code before our hooks.

The callback is made after static TLS setup and before title library entry
points/the main entry. The shared 32-byte version-1 notification carries
image base, image size and original path. Dependencies stay loaded for the
process lifetime. Failure is reported and does not suppress title startup.
No value means no DLL loading. Removing the setting disables this boundary.

This source adapter does not establish full XValkyrie title compatibility,
ScriptHook compatibility or renderer correctness. Victory is the first live
qualification target because it already runs our current checkpoint.
