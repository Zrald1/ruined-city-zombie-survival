#!/usr/bin/env bash
# Regenerates the Ruined City audio with the ElevenLabs CLI (run from this folder).
V=SOYHLrjzK2X1ezoPC6cr   # Harry - Fierce Warrior
say(){ [ -s "$1.wav" ] && return; elevenlabs text-to-speech convert --voice-id $V --model-id eleven_v4 --output-format wav_24000 --text "$2" --output "$1.wav" -q || echo "FAIL $1"; }
sfx(){ [ -s "$1.wav" ] && return; elevenlabs text-to-sound-effects convert --output-format wav_24000 --duration-seconds "$2" ${4:+--loop true} --prompt-influence 0.5 --text "$3" --output "$1.wav" -q || echo "FAIL $1"; }
say vo_hurt_1 "[grunts in pain] Agh!"
say vo_hurt_2 "[winces] Argh, damn it!"
say vo_hurt_3 "[groans in pain] Unh!"
say vo_bitten_1 "[screaming] Get off me!"
say vo_bitten_2 "[panicked shouting] It bit me! It bit me!"
say vo_bitten_3 "[yelling in pain] Aaagh! Let go!"
say vo_fire_1 "[shouting] Contact!"
say vo_fire_2 "[shouting aggressively] Eat this!"
say vo_fire_3 "[shouting] Stay back!"
say vo_reload_1 "[urgent] Reloading!"
say vo_reload_2 "[urgent] Changing mags!"
say vo_empty_1 "[frustrated] I'm out of ammo!"
say vo_run_1 "[out of breath] Keep moving... keep moving!"
say vo_tired_1 "[panting heavily] Can't... keep running..."
say vo_death_1 "[dying, weak groan] No... not like this..."
sfx sfx_rifle_loop 1.5 "assault rifle sustained full automatic fire, close, punchy, dry, seamless" loop
sfx sfx_reload 2.2 "rifle reload: magazine release, magazine out, new magazine in, bolt racked, close"
sfx sfx_dry 0.5 "empty rifle dry fire click"
sfx sfx_step_1 0.5 "single heavy boot footstep on gritty broken concrete"
sfx sfx_step_2 0.5 "single soldier boot step on debris and small stones"
sfx sfx_step_3 0.5 "single boot step on cracked pavement with gravel"
sfx sfx_bite 1.0 "zombie biting flesh, wet crunch, horror game"
sfx sfx_zombie_growl_1 2.0 "single zombie low guttural growl"
sfx sfx_zombie_growl_2 2.0 "single zombie raspy moan"
sfx sfx_zombie_attack 1.0 "single zombie aggressive snarl lunge attack"
sfx sfx_zombie_death 1.5 "single zombie dying gurgle and body collapse"
sfx amb_city_loop 20 "ruined empty city ambience, wind through broken buildings, distant crows, creaking metal, very distant moans" loop
