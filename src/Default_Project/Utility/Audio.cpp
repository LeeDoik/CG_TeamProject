#include "Audio.h"
#define MA_NO_FLAC
#define MA_NO_NULL
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio/miniaudio.h>
#include <iterator>
#include <string>

namespace {
	struct Clip {
		ma_sound sound{};
		bool loaded = false;
	};

	struct Cue {
		const char* file;
		float volume;
		unsigned intervalMs;
		Clip clip{};
		ma_uint64 nextPlayMs = 0;
	};

	// Audio::Effect 순서. 같은 소리가 짧은 간격으로 겹치지 않게 종류별로 한 음성만 쓴다.
	Cue effects[] = {
		{ "jump",       0.78f, 100 }, { "land",       0.50f, 150 },
		{ "unfold",     0.85f, 180 }, { "fold",       0.85f, 180 },
		{ "blocked",    0.78f, 240 }, { "warning",    0.71f, 600 },
		{ "hurt",       0.90f, 180 }, { "stomp",      0.86f, 130 },
		{ "fall",       0.85f, 220 }, { "checkpoint", 0.83f, 280 },
		{ "pickup",     0.79f, 200 }, { "clear",      0.77f, 500 },
		{ "ending",     0.78f, 800 }, { "select",     0.64f,  90 }
	};
	static_assert(std::size(effects) == Audio::EffectCount);

	struct Track {
		const char* name;
		Clip clip{};
	};
	Track music[] = { { "morning" }, { "afternoon" }, { "sunset" }, { "night" } };
	constexpr float musicVolume = 0.28f;
	constexpr unsigned fadeMs = 550;
	Track* current = nullptr;
	ma_engine engine{};
	bool ready = false;
	bool muted = false;

	void Load(Clip& clip, const std::string& path, float volume) {
		// 시작할 때 PCM으로 풀어 둔다. 점프나 스테이지 전환 중에는 파일을 읽지 않는다.
		const auto flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
		clip.loaded = ma_sound_init_from_file(&engine, path.c_str(), flags, nullptr, nullptr, &clip.sound) == MA_SUCCESS;
		if (clip.loaded) ma_sound_set_volume(&clip.sound, volume);
	}

	void Unload(Clip& clip) {
		if (clip.loaded) ma_sound_uninit(&clip.sound);
		clip.loaded = false;
	}
}

void Audio::Init() {
	if (ready || ma_engine_init(nullptr, &engine) != MA_SUCCESS) return;
	ready = true;
	for (Cue& cue : effects) {
		Load(cue.clip, std::string("Assets/Audio/sfx/") + cue.file + ".wav", cue.volume);
	}
	for (Track& track : music) {
		Load(track.clip, std::string("Assets/Audio/bgm/") + track.name + ".mp3", musicVolume);
		if (track.clip.loaded) ma_sound_set_looping(&track.clip.sound, MA_TRUE);
	}
}

void Audio::Play(Effect effect) {
	if (!ready || static_cast<unsigned>(effect) >= std::size(effects)) return;
	Cue& cue = effects[effect];
	const ma_uint64 now = ma_engine_get_time_in_milliseconds(&engine);
	if (!cue.clip.loaded || now < cue.nextPlayMs) return;
	ma_sound_seek_to_pcm_frame(&cue.clip.sound, 0);
	if (ma_sound_start(&cue.clip.sound) == MA_SUCCESS) cue.nextPlayMs = now + cue.intervalMs;
}

void Audio::StopMusic() {
	if (!current) return;
	ma_sound_stop_with_fade_in_milliseconds(&current->clip.sound, fadeMs);
	current = nullptr;
}

void Audio::SetTheme(std::string_view theme) {
	if (!ready) return;
	if (theme == "day") theme = "morning";
	for (Track& track : music) {
		if (theme != track.name || !track.clip.loaded) continue;
		if (current == &track) return;
		StopMusic();
		ma_sound* sound = &track.clip.sound;
		// 지난번 페이드의 정지 예약을 지워 같은 테마에 다시 와도 처음부터 들리게 한다.
		ma_sound_set_stop_time_in_pcm_frames(sound, MA_UINT64_MAX);
		ma_sound_seek_to_pcm_frame(sound, 0);
		ma_sound_set_fade_in_milliseconds(sound, 0.0f, 1.0f, fadeMs);
		if (ma_sound_start(sound) == MA_SUCCESS) current = &track;
		return;
	}
	StopMusic();
}

void Audio::SetMusicPaused(bool paused) {
	// 효과음과 M 키의 전체 음량을 유지하고, 교차 페이드 중인 곡도 함께 줄인다.
	const float volume = musicVolume * (paused ? 0.35f : 1.0f);
	for (Track& track : music) {
		if (track.clip.loaded) ma_sound_set_volume(&track.clip.sound, volume);
	}
}

void Audio::ToggleMute() {
	if (!ready) return;
	muted = !muted;
	ma_engine_set_volume(&engine, muted ? 0.0f : 1.0f);
}

void Audio::Shutdown() {
	if (!ready) return;
	current = nullptr;
	for (Cue& cue : effects) {
		Unload(cue.clip);
		cue.nextPlayMs = 0;
	}
	for (Track& track : music) Unload(track.clip);
	ma_engine_uninit(&engine);
	ready = false;
	muted = false;
}
