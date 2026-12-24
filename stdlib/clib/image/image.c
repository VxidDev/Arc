#include "../../../include/object.h"
#include "../../../include/utils.h"
#include "../../../include/repl/repl.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

static Object* unwrapPointer(Object* obj, size_t argN, void** out) {
  Object* err = enforceType(obj, OBJ_POINTER, argN);
  if (err) return err;

  void* ptr = ((Pointer*)obj)->ptr;
  if (!ptr) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument %zu to be a non-null pointer.", argN);
    return (Object*)initProgramError(buf);
  }

  *out = ptr;
  return NULL;
}

Object* arcImg_load_texture(Object** args, size_t argCount) {
  (void)argCount;

  void* rendererPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &rendererPtr); // renderer
  if (err) return err;

  err = enforceType(args[1], OBJ_STRING, 2); // path
  if (err) return err;
  
  SDL_Renderer* renderer = (SDL_Renderer*)rendererPtr;
  char* path = ((String*)args[1])->value;

  SDL_Texture* texture = IMG_LoadTexture(renderer, path);

  if (!texture) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not load texture: %s", SDL_GetError());

    return (Object*)initProgramError(buf);
  }

  return (Object*)initPointer(texture);
}

Object* arcImg_render_texture(Object** args, size_t argCount) {
  (void)argCount;

  void* rendererPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &rendererPtr); // renderer
  if (err) return err;

  void* texturePtr = NULL;
  err = unwrapPointer(args[1], 2, &texturePtr); // texture
  if (err) return err;

  if (args[2]->type != OBJ_NULL && args[2]->type != OBJ_POINTER) { // position
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument 3 to be object of type 'null' or 'pointer', received '%s'", typeofobj(args[2]));
    return (Object*)initProgramError(buf);
  }

  SDL_Renderer* renderer = (SDL_Renderer*)rendererPtr;
  SDL_Texture* texture = (SDL_Texture*)texturePtr;
  SDL_FRect* rect = args[2]->type == OBJ_NULL ? NULL : (SDL_FRect*)((Pointer*)args[2])->ptr;
  
  if (!SDL_RenderTexture(renderer, texture, NULL, rect)) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not render texture: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }

  return (Object*)initInt(1);
}

Object* __registerFlipConstants(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;
  
  setTable(variables, internIdentifier("FLIP_NONE", 9), VAL_INT(SDL_FLIP_NONE));
  setTable(variables, internIdentifier("FLIP_VERTICAL", 13), VAL_INT(SDL_FLIP_VERTICAL));
  setTable(variables, internIdentifier("FLIP_HORIZONTAL", 15), VAL_INT(SDL_FLIP_HORIZONTAL));

  return (Object*)initInt(1);
}

Object* arcImg_render_texture_rotated(Object** args, size_t argCount) {
  (void)argCount;

  void* rendererPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &rendererPtr); // renderer
  if (err) return err;

  void* texturePtr = NULL;
  err = unwrapPointer(args[1], 2, &texturePtr); // texture
  if (err) return err;

  if (args[2]->type != OBJ_NULL && args[2]->type != OBJ_POINTER) { // position
    char buf[256];
    snprintf(buf, sizeof(buf), "Expected argument 3 to be object of type 'null' or 'pointer', received '%s'", typeofobj(args[2]));
    return (Object*)initProgramError(buf);
  }
  
  if (args[3]->type != OBJ_NUMBER_INT && args[3]->type != OBJ_NUMBER_FLOAT) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Expected argument 4 to be object of type 'int' or 'float', received '%s'", typeofobj(args[3]));
    return (Object*)initProgramError(buf);
  }

  err = enforceType(args[4], OBJ_NUMBER_INT, 5); // flip mode
  if (err) return err;

  SDL_Renderer* renderer = (SDL_Renderer*)rendererPtr;
  SDL_Texture* texture = (SDL_Texture*)texturePtr;
  SDL_FRect* rect = args[2]->type == OBJ_NULL ? NULL : (SDL_FRect*)((Pointer*)args[2])->ptr;
  double angle = args[3]->type == OBJ_NUMBER_FLOAT ? ((Number*)args[3])->as.f : (double)((Number*)args[3])->as.i;
  SDL_FlipMode flip = (SDL_FlipMode)((Number*)args[4])->as.i;

  if (!SDL_RenderTextureRotated(renderer, texture, NULL, rect, angle, NULL, flip)) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not render rotated texture: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }

  return (Object*)initInt(1);
}

Object* arcImg_destroy_texture(Object** args, size_t argCount) {
  (void)argCount;

  void* texturePtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &texturePtr); // texture
  if (err) return err;

  SDL_Texture* texture = (SDL_Texture*)texturePtr;
  SDL_DestroyTexture(texture);
  ((Pointer*)args[0])->ptr = NULL;

  return (Object*)initInt(1);
}
