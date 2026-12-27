#include "engine_texture.h"

#include <GLES3/gl3.h>
#include <carrace_api.h>

struct _EngineTexture {
  FlTextureGL parent_instance;
  GLuint placeholder;
};
G_DECLARE_FINAL_TYPE(EngineTexture, engine_texture, ENGINE, TEXTURE, FlTextureGL)
G_DEFINE_TYPE(EngineTexture, engine_texture, fl_texture_gl_get_type())

static FlTextureRegistrar* g_registrar = nullptr;
static EngineTexture* g_texture = nullptr;

// Called on the engine's render thread; the registrar is thread-safe.
static void on_frame(void*) {
  fl_texture_registrar_mark_texture_frame_available(g_registrar, FL_TEXTURE(g_texture));
}

// Called on Flutter's raster thread with its GL context current. The first call
// is the only moment that context is reachable, so sharing is set up here.
static gboolean engine_texture_populate(FlTextureGL* texture, uint32_t* target, uint32_t* name,
                                        uint32_t* width, uint32_t* height, GError** error) {
  EngineTexture* self = ENGINE_TEXTURE(texture);
  *target = GL_TEXTURE_2D;
  CrEngine* engine = cr_current();
  if (engine != nullptr) {
    cr_attach_current_context(engine, on_frame, nullptr);
    if (cr_acquire_frame(engine, name, width, height)) return TRUE;
  }
  if (self->placeholder == 0) {
    const uint8_t black[4] = {0, 0, 0, 255};
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glGenTextures(1, &self->placeholder);
    glBindTexture(GL_TEXTURE_2D, self->placeholder);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
  }
  *name = self->placeholder;
  *width = *height = 1;
  return TRUE;
}

static void engine_texture_class_init(EngineTextureClass* klass) {
  FL_TEXTURE_GL_CLASS(klass)->populate = engine_texture_populate;
}
static void engine_texture_init(EngineTexture* self) {
  self->placeholder = 0;
}

static void on_method_call(FlMethodChannel*, FlMethodCall* call, gpointer) {
  g_autoptr(FlMethodResponse) response = nullptr;
  if (g_strcmp0(fl_method_call_get_name(call), "createTexture") == 0) {
    if (g_texture == nullptr) {  // survives hot restart
      g_texture = ENGINE_TEXTURE(g_object_new(engine_texture_get_type(), nullptr));
      fl_texture_registrar_register_texture(g_registrar, FL_TEXTURE(g_texture));
    }
    fl_texture_registrar_mark_texture_frame_available(g_registrar, FL_TEXTURE(g_texture));
    g_autoptr(FlValue) id = fl_value_new_int(fl_texture_get_id(FL_TEXTURE(g_texture)));
    response = FL_METHOD_RESPONSE(fl_method_success_response_new(id));
  } else {
    response = FL_METHOD_RESPONSE(fl_method_not_implemented_response_new());
  }
  fl_method_call_respond(call, response, nullptr);
}

void engine_texture_register(FlView* view) {
  g_autoptr(FlPluginRegistrar) registrar =
      fl_plugin_registry_get_registrar_for_plugin(FL_PLUGIN_REGISTRY(view), "CarraceEngine");
  g_registrar = FL_TEXTURE_REGISTRAR(g_object_ref(fl_plugin_registrar_get_texture_registrar(registrar)));
  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  static FlMethodChannel* channel = fl_method_channel_new(fl_plugin_registrar_get_messenger(registrar),
                                                          "carrace/host", FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(channel, on_method_call, nullptr, nullptr);
}

void engine_texture_shutdown() {
  cr_stop(cr_current());
}
