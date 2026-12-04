# Audio: Xbox DirectSound on SDL2

`src/platform/xdk/audio/` replaces the Xbox DirectSound library with a
software mixer on the SDL audio device (48 kHz, S16 stereo, opened by
`src/platform/sdl/platform.c`). The header is `include/xdk/dsound.h`.

| File | What it does |
| --- | --- |
| `dsound.c` | the device object, buffers and their controls |
| `mix.c` | the mixer, the fixed-clock ring, `gdl_audio_mix` and `gdl_audio_frame` |
| `adpcm.c` | Xbox ADPCM block decoder |
| `tests/test_dsound.c` | headless tests (`xdk_audio_dsound`) |

## What the game calls

`docs/platform-api.md` counts 11 named DSound functions plus 14 calls into
DSOUND code that `symbols.txt` doesn't name. Disassembling each callee in
the player's XBE (observation only, with capstone as
`tools/scripts/platform_api.py` does) shows the flat functions are thin
wrappers: they turn the interface pointer into the object (the device
interface sits 8 bytes in, the buffer interface 0x1C bytes in) and call one
`CDirectSound`/`CDirectSoundBuffer` method, which names them. Several
`symbols.txt` labels in this range are on the wrong wrapper:

| Address | `symbols.txt` says | Wraps | So it is | Calls from |
| --- | --- | --- | --- | --- |
| 0xD5A0E | `_IDirectSound_GetCaps@8` | `CDirectSound::GetTime` | `IDirectSound_GetTime@8` | wmvplayer 2 |
| 0xD5A2A | `_IDirectSound_GetSpeakerConfig@8` | `CDirectSoundBuffer::SetVolume` | `IDirectSoundBuffer_SetVolume@8` | iop 1 |
| 0xD5A46 | (unnamed) | 0xD59C0 (the map's `CDirectSoundBuffer::SetPitch`, same size) | `IDirectSoundBuffer_SetMixBinVolumes@8`: `SetChannelVolume` passes a DSMIXBINS from its stack | iop 1 |
| 0xD5A62 | (unnamed; `SetLoopRegion@12` is labelled at 0xD5A7E, inside it) | `CDirectSoundBuffer::Play` | `IDirectSoundBuffer_Play@16` | iop 2 |
| 0xD5A86 | (unnamed) | 0xD5579, which calls `CMcpxBuffer::Stop` | `IDirectSoundBuffer_Stop@4` | iop 3 |
| 0xD5A9E | `_IDirectSoundBuffer_GetStatus@8` | 0xD55C8 | (as named) | iop 4 |
| 0xD5ABA | `_IDirectSoundBuffer_GetCurrentPosition@12` | 0xD5619 | (as named) | iop 2 |
| 0xD5ADA | (unnamed) | tail jump to `CDirectSoundStream::Pause` | `IDirectSoundStream_Pause@8` | wmvplayer 3 |
| 0xD5ADF | (unnamed) | `CDirectSound::DoWork` on the global device | `DirectSoundDoWork@0` | wmvplayer 1 |
| 0xD5DE7 | (unnamed) | `CDirectSoundBuffer::SetFormat` | `IDirectSoundBuffer_SetFormat@8` | iop 2 |
| 0xD5E03 | (unnamed) | `CDirectSoundBuffer::SetFrequency` | `IDirectSoundBuffer_SetFrequency@8` | iop 2 |
| 0xD6295 | `_IDirectSound_SetAllParameters@12` | `CDirectSoundBuffer::SetBufferData` | `IDirectSoundBuffer_SetBufferData@12` | iop 2 |

The rest (`DirectSoundCreate@12`, `DirectSoundCreateBuffer@8`,
`IDirectSound_CreateSoundBuffer@16`, `IDirectSound_AddRef@4`,
`IDirectSound_Release@4`, `IDirectSoundBuffer_AddRef@4`) are as named.
The 10 unnamed IOP calls are SetPitch 1, Play 2, Stop 3, SetFormat 2 and
SetFrequency 2; the 4 WMV calls are stream Pause 3 and DoWork 1.

So the game never calls GetCaps, GetSpeakerConfig or the 3D
SetAllParameters. The port still provides them, with the usual buffer set
(Lock, Unlock, SetCurrentPosition, SetLoopRegion, SetHeadroom, SetMixBins,
SetMixBinVolumes, SetPosition, SetVelocity, SetAllParameters).

### How the game uses them

- `_aud_init` creates one device and 14 buffers. Each `DSBUFFERDESC` is
  `{0x18, 0xA0, 0, &wfx, &mixbins, 0}`: control frequency and volume, no
  bytes (the data comes later), 12 kHz mono 16-bit PCM, and two mix bins,
  front left and right at 0 dB. It AddRefs each buffer.
- The IOP sound driver (`adsAssignVoices`, `samplePlayOnVoice`,
  `voicePlayNextSample`) then per voice calls SetFormat, SetFrequency,
  SetBufferData (pointing at its own sample memory) and Play with flags 2
  (once) or 3 (looping). The formats are 12 kHz mono 16-bit PCM, or
  `{0x69, 1 channel, 48000 Hz, 27000 B/s, block 36, 4 bits, cbSize 2,
  64 samples per block}`. It polls GetStatus and, for the stream buffer
  (the 14th), GetCurrentPosition.
- `XAudioCalculatePitch` computes `round(4096 * log2(freq / 48000))`, so a
  pitch is 4096ths of an octave from 48 kHz. SetPitch uses that.

## Xbox ADPCM

Format tag 0x0069. Each block holds 64 samples per channel in 36 bytes:

    int16 first sample, uint8 step index (0..88), uint8 zero,
    32 bytes of 4-bit IMA codes, low nibble first

The decoder uses the public IMA ADPCM step and index tables. Checked on
the disc (the stereo `STREAMS/*.ads` music, 24 kHz, blocks interleaved per
channel every 36 bytes; observation only, nothing kept):

- every header has its fourth byte 0 and a step index at most 88;
- the last nibble of every block is 0, and the next block's step index
  equals the index after 63 codes in every block checked (thousands, two
  streams). So a block is the header sample plus 63 decoded codes, and the
  64th code is padding.

Stereo buffers use the IMA ADPCM WAV layout (both headers, then 4 bytes of
codes per channel in turn). The game itself only plays mono ADPCM buffers;
the driver plays the stereo streams as two mono voices.

## Mixer

- Each voice is resampled at `frequency / 48000` with a Q16 step
  (SetFrequency 0 means the format's rate; SetPitch and SetFrequency
  overwrite each other); see Resampling below.
- The accumulator keeps 4 bits below the output's last one, rounded once
  when the voices are summed, so quiet voices aren't truncated first.
- Volume and mix-bin volumes are hundredths of a dB, added together and
  turned into a Q16 gain `10^(dB/20)`; -10000 is silence. Bin 0 goes left,
  bin 1 right, bin 2 (centre) to both at -3 dB; other bins are ignored. A
  buffer created without mix bins plays to front left and right.
- Voice headroom comes off every bin, as on the Xbox: the XDK's
  `CDirectSoundVoiceSettings::Initialize` (0xD5F99 in the retail XBE) gives
  a buffer 600 (6 dB) unless it is 3D, mix-in or effects-in, and its
  SetVolume and `ConvertVolumeValues` subtract it from the volume. The game
  never calls SetHeadroom, so every voice it plays is 6 dB down. Without
  it the combat mix clipped: a headless real-clock A1 had 2.4% of its
  samples at full scale, F2 5.8%. Mix-bin headroom (`SetMixBinHeadroom`,
  one 6 dB step per speaker bin by default) is not modelled.
- Looping wraps into the loop region (SetLoopRegion, bytes; length 0 means
  to the end). A one-shot that reaches the end stops and rewinds to 0.
- Play with bit 1 (`DSBPLAY_FROMSTART`, the game's flag 2) restarts from
  the start; without it Play resumes where Stop left off.
- 3D calls are accepted and ignored.

### Resampling

The game's voices are 12 kHz PCM and the music 24 kHz ADPCM, so almost
everything heard is upsampled 2x to 4x. Linear interpolation, which the
mixer used first, dulls the top of the source's band (a 4 kHz tone in a
12 kHz voice came out 3 dB down) and leaves the band's mirror images, at
8 and 16 kHz for that tone, only 12 and 21 dB below it: a metallic fizz on
every effect and voice line.

The mixer now uses a 16-tap Kaiser-windowed sinc (beta 6, cutoff 0.95 of
the source's Nyquist) in 512 phases, Q14, built once at start. It is flat
to 0.4 of the source rate and puts the images about 80 dB down
(`test_resample_images` checks more than 60). Each phase's taps sum to
exactly 1.0, so DC passes unchanged, and a voice at 48 kHz with no pitch is
copied sample for sample. Each voice keeps a window of 16 source frames in
play order (pos - 7 to pos + 8), so a loop's end runs into its start with
no click; the window is refilled after Play, SetCurrentPosition, Unlock or
any format, data, rate or loop change. `GDL_AUDIO_RESAMPLE=linear` brings
the old interpolation back.

The netplay cushion's 0.5% rate trim uses the same kernel on the ring at
48 kHz; linear interpolation there swept the treble as the trim drifted
(down 8 dB at 18 kHz halfway between frames).

Positions, cursors and status still follow `pos` and `frac` exactly as
before, so nothing the game reads changes; the kernel only changes what is
heard. Audio is not part of the lockstep state.

Cost: on the PC's Win32 build, 100 s of 14 looping voices (12 PCM at
11-14 kHz, 2 ADPCM at 24 kHz) mix in 1.14 s of CPU against 0.71 s with
linear interpolation, about 1% of one core. The Switch's A57 should need
roughly 3 to 4 times that in the worst case, every voice playing at once.

### Clicks: volume ramps and release tails

The game changes a playing voice in steps. SetVolume and SetMixBinVolumes
took effect on the next output frame, and Stop, a Play from the start on a
voice still playing, new data (SetBufferData) or a new position cut the
waveform wherever it was. Every level's mix had steps of up to half of full
scale in one sample, heard as clicks. Most came from the sound bank
(`code/iop/bank.c`): it stops or restarts a voice mid-sound to steal it or
chain the next sample, and a positional sound's pan swaps sides
(`AudioAng` gives a sound ahead of the listener a negative pan, which
`voiceSetVolPan` turns into a right bin near full scale). In B5 a 2,400-frame
bot run had 43 such jumps, E1 14, H1 17. The original code does the same
(the boot path's mix has the same right-heavy pan), so this is the mixer
smoothing what the game asks for, not a change to it:

- Each voice's gain follows its target by at most `GDL_MIX_RAMP` a frame,
  a full-scale change in 5 ms. A voice that starts from stopped takes its
  gain at once.
- A sound that starts fades in over 1 ms (`GDL_MIX_FADE`).
- When a playing voice is cut off or jumps (Stop, Play from the start, new
  data, a new position) or a one-shot ends, the last value it gave becomes
  a tail that falls to silence in about 10 ms (`GDL_MIX_TAIL`), so the
  waveform doesn't step.

After it the same runs have no jumps from voice changes (B5's 9 left are
sharp edges in the samples themselves and clipping). Positions, cursors and
status are unchanged, so nothing the game reads changes.

### Limiter

Even with the voice headroom, four players in a big fight sum past full
scale: bot runs with four players clipped 0.8% to 1.5% of their samples
(A6 1.0%, H1 1.5%, F2 0.9%, B5 0.8%), heard as harsh distortion on the
loudest hits. Mix-bin headroom, which might account for it on the Xbox, is
not modelled, and modelling it would make everything 6 dB quieter.

Instead the output goes through a stereo-linked peak limiter: a frame
whose louder channel would pass the ceiling (30000, about -0.8 dBFS) sets
the gain that brings it down to it at once, with no look-ahead so nothing
is delayed, and the gain comes back with a 60 ms time constant. Below the
ceiling the mix is unchanged, bit for bit. The same runs after it: no
clipped samples, peaks at 30,016, the whole run's loudness 1.4 to 2 dB
lower (all of it in the fights). `GDL_AUDIO_LIMIT=0` turns it off.

### Recording the mix

`GDL_AUDIO_DUMP=<file.wav>` (fixed clock) writes every frame the game
mixes to a 48 kHz 16-bit stereo WAV, whether or not a device plays it, so
the same run and pad script give the same file. The header is rewritten
each frame, so the file is whole however the game stops. With
`GDL_AUDIO_RESAMPLE` it gives before-and-after recordings of one run.
The recordings come from the player's disc: keep them out of the repo.

### Cursors and status

GetCurrentPosition's play cursor is the byte offset of the next source
frame the mixer reads (for ADPCM, the start of its block). The write cursor
is one block past it (one PCM frame, or one ADPCM block), wrapped. Both are
wrapped into the buffer as soon as the mixer passes the end, so they always
match what has been mixed. GetStatus reports `DSBSTATUS_PLAYING` and
`DSBSTATUS_LOOPING`. GetTime is the mixed audio in 100 ns units.

### Clock and determinism

- Fixed clock (`gdl_config.fixed_clock`, on when headless):
  `gdl_audio_frame`, called once per frame before the clock advances, mixes
  exactly 800 frames (48000 / 60) into a 16384-frame ring. The SDL callback
  only drains it (in netplay through a cushion, below); an underrun plays
  silence, and when nothing drains (a
  headless run going faster than real time) the oldest frames are dropped.
  Cursors and output depend only on the frame count and the game's calls.
- Real clock: the SDL callback mixes what it asks for.

### Netplay: the cushion

In a netplay session (docs/netplay.md) every frame mixes 1,632 frames (34
ms) and then may wait for another console's pads. With only about a frame
in the ring, any wait of more than a few milliseconds left the device with
nothing to play: silence for a moment, on every console at once, heard as
a sputter whenever the network jittered.

In a session the callback therefore keeps a cushion: it starts playing
only once the ring holds 70 ms, plays the ring a hair faster or slower
than 48 kHz to keep it there (linear interpolation, at most 0.5% either
way, which nobody hears), and if it still runs dry, waits for the whole
cushion again, which is one clean gap instead of crackle. It costs 70 ms of
sound latency, in sessions only. What is mixed is unchanged; only when the
device plays it moves. `GDL_AUDIO_CUSHION_MS` sets the cushion (0 turns it
off; a number also turns it on outside sessions). Sessions log
`gdl: audio: the sound ran dry N times so far` at most every 2 s when the
count changes.

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | pc64 host and joiner, paced, through badnet.py (40 ms round trip, ±25 ms jitter), delay forced to 2 so frames keep waiting, 1,800 frames | Without the cushion (`GDL_AUDIO_CUSHION_MS=0`) the sound ran dry 156 times on the host and 164 on the joiner in the minute; with it, once on each, while the game was still loading. MATCH both. |

The mixer is integer-only after the gain and rate conversions and the
kernel table, so two runs of the same calls give byte-identical output
(tested).

### Threads

One spinlock (`SDL_AtomicLock`) guards the voice list and every field the
mixer reads; the game thread takes it in each call, the SDL thread while
mixing or draining. Sample data set with SetBufferData is read in place
from the game's memory, as on the Xbox, so the game must not free it while
the buffer can play.

## Not done yet

- `IDirectSoundStream` (the Xbox WMV player's movie audio) is a stub:
  Pause returns S_OK and nothing streams. `CreateSoundStream` isn't called
  directly. The 64-bit builds' own movie player plays its sound through a
  looping `DirectSoundCreateBuffer` buffer instead ([movies.md](movies.md)).
- No 3D, effects, notifications, or mix-bin headroom.
- `DSCAPS`, `DS3DBUFFER` and `DS3DLISTENER` aren't filled by the game, so
  their layouts (four counters; the public DirectSound 3D layouts, 64 bytes
  each) are unchecked against it. `DSSPEAKER_STEREO`'s value is unchecked
  too.
