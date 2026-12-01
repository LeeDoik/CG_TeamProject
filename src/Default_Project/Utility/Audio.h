#pragma once
#include <string_view>

namespace Audio {
	enum Effect { Jump, Land, Unfold, Fold, Blocked, Warning, Hurt, Stomp, Fall, Checkpoint, Pickup, Clear, Ending, Select, EffectCount };

	void Init();
	void Play(Effect effect);
	void SetTheme(std::string_view theme);
	void StopMusic();
	void SetMusicPaused(bool paused);
	void ToggleMute();
	void Shutdown();
}
