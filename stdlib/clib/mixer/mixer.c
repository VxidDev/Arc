#include "../../../include/object.h"
#include "../../../include/utils.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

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

Object* arcMixer_init(Object** args, size_t argCount) {
  (void)argCount;
  (void)args;

  if (!SDL_Init(SDL_INIT_AUDIO)) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not initialize SDL's audio-system: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }

  if (!MIX_Init()) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not initialize SDL_mixer: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }
  
  MIX_Mixer* mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);

  if (!mixer) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not create mixer: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }

  return (Object*)initPointer(mixer);
}

Object* arcMixer_quit(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  MIX_Quit();
  SDL_QuitSubSystem(SDL_INIT_AUDIO);

  return (Object*)initInt(1);
}

Object* arcMixer_load_audio(Object** args, size_t argCount) {
  (void)argCount;

  void* mixerPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &mixerPtr); // mixer
  if (err) return err;

  err = enforceType(args[1], OBJ_STRING, 2); // sound path
  if (err) return err;

  MIX_Mixer* mixer = (MIX_Mixer*)mixerPtr;
  char* path = ((String*)args[1])->value;

  MIX_Audio* sound = MIX_LoadAudio(mixer, path, true);

  if (!sound) {
    char buf[512];
    snprintf(buf, sizeof(buf), "Could not load sound: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }

  MIX_Track* track = MIX_CreateTrack(mixer);

  if (!track) {
    MIX_DestroyAudio(sound);

    char buf[512];
    snprintf(buf, sizeof(buf), "Could not create track: %s", SDL_GetError());
    return (Object*)initProgramError(buf);
  }

  Object* sd = (Object*)initPointer(sound);
  Object* tk = (Object*)initPointer(track);

  return (Object*)initList((Object*[]){ sd, tk }, 2, 2);
}

Object* arcMixer_play_sound(Object** args, size_t argCount) {
  (void)argCount;

  void* trackPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &trackPtr); // track
  if (err) return err;

  void* audioPtr = NULL;
  err = unwrapPointer(args[1], 2, &audioPtr); // sound
  if (err) return err;

  err = enforceType(args[2], OBJ_NUMBER_INT, 3); // loop
  if (err) return err;

  MIX_Track* track = (MIX_Track*)trackPtr;
  MIX_Audio* audio = (MIX_Audio*)audioPtr;
  int64_t loop = ((Number*)args[2])->as.i; // -1 = loop forever / 0 = play once

  MIX_SetTrackAudio(track, audio);
  MIX_PlayTrack(track, loop);
  
  return (Object*)initInt(1);
}

Object* arcMixer_destroy_mixer(Object** args, size_t argCount) {
  (void)argCount;

  void* mixerPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &mixerPtr); // mixer
  if (err) return err;

  MIX_Mixer* mixer = (MIX_Mixer*)mixerPtr;

  MIX_DestroyMixer(mixer);
  ((Pointer*)args[0])->ptr = NULL;

  return (Object*)initInt(1);
}

Object* arcMixer_track_playing(Object** args, size_t argCount) {
  (void)argCount;

  void* trackPtr = NULL;
  Object* err = unwrapPointer(args[0], 1, &trackPtr);
  if (err) return err;

  MIX_Track* track = (MIX_Track*)trackPtr;

  if (MIX_TrackPlaying(track)) {
    return (Object*)initInt(1);
  } else {
    return (Object*)initInt(0);
  }
}

Object* arcMixer_disable_signal_handlers(Object** args, size_t argCount) {
  (void)args;
  (void)argCount;

  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");

  return (Object*)initInt(1);
}
