#ifndef RUNNER_ENGINE_TEXTURE_H_
#define RUNNER_ENGINE_TEXTURE_H_

#include <flutter_linux/flutter_linux.h>

// Registers the "carrace/host" channel. `createTexture` exposes the engine
// created by Dart (cr_create) as a zero-copy GPU texture and returns its id.
void engine_texture_register(FlView* view);

// Joins the engine threads; call before the Flutter view is destroyed.
void engine_texture_shutdown();

#endif  // RUNNER_ENGINE_TEXTURE_H_
