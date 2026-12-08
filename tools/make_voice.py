#!/usr/bin/env python3
"""Make cocorover/voice.h: the sentences CocoRover Premium can say.

    python3 tools/make_voice.py                    # computer voice (needs espeak-ng and ffmpeg)
    python3 tools/make_voice.py --record my_voice  # your own recordings (needs ffmpeg)

With --record, put WAV, MP3 or M4A files in that folder, named like
id_hello.wav, en_hello.wav, id_play.wav ... (names are in PHRASES below).
A sentence without a recording keeps the computer voice.
Keep each recording shorter than 3 seconds. Needs Python 3 and numpy.
"""
import argparse
import pathlib
import subprocess
import sys
import tempfile
import wave

import numpy as np

RATE = 16000
LANGS = ["id", "en"]  # order matters: 0 = Indonesian, 1 = English

# key, Indonesian, English. The order matches the buttons on the page.
# "Koko" is how an Indonesian computer voice says "Coco" (its "c" sounds like "ch").
# [[...]] spells out sounds where plain Indonesian text came out wrong.
PHRASES = [
    ("hello",  "Halo! Aku Koko Rover.",     "Hello! I am Coco Rover."),
    ("play",   "Ayo [[b@Rm'a?in]]!",       "Let's play!"),
    ("thanks", "Terima kasih!",             "Thank you!"),
    ("hooray", "[[hoR'e]]! [[hoR'e]]!",   "Hooray!"),
    ("excuse", "Permisi, aku mau [[l'@wat]].", "Excuse me, coming through."),
    ("bye",    "Sampai jumpa!",             "See you later!"),
]

STEPS = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
    449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
]
INDEX_CHANGE = [-1, -1, -1, -1, 2, 4, 6, 8]


def step_decode(nibble, predictor, index):
    step = STEPS[index]
    diff = step >> 3
    if nibble & 4:
        diff += step
    if nibble & 2:
        diff += step >> 1
    if nibble & 1:
        diff += step >> 2
    predictor += -diff if nibble & 8 else diff
    predictor = max(-32768, min(32767, predictor))
    index = max(0, min(88, index + INDEX_CHANGE[nibble & 7]))
    return predictor, index


def encode(samples):
    """16-bit samples to 4-bit IMA ADPCM, low half of each byte first."""
    predictor, index, nibbles = 0, 0, []
    for sample in samples.tolist():
        step = STEPS[index]
        diff = sample - predictor
        nibble = 8 if diff < 0 else 0
        diff = abs(diff)
        if diff >= step:
            nibble |= 4
            diff -= step
        if diff >= step >> 1:
            nibble |= 2
            diff -= step >> 1
        if diff >= step >> 2:
            nibble |= 1
        predictor, index = step_decode(nibble, predictor, index)
        nibbles.append(nibble)
    if len(nibbles) % 2:
        nibbles.append(0)
    return bytes(nibbles[i] | (nibbles[i + 1] << 4) for i in range(0, len(nibbles), 2))


def decode(data, count):
    predictor, index, out = 0, 0, []
    for i in range(count):
        nibble = (data[i // 2] >> (4 * (i % 2))) & 15
        predictor, index = step_decode(nibble, predictor, index)
        out.append(predictor)
    return np.array(out, dtype=np.int16)


def load(path):
    """Any audio file to clean, trimmed, evenly loud 16 kHz mono."""
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(path), "-af", "highpass=f=180", "-ac", "1",
         "-ar", str(RATE), "-f", "s16le", "-"], check=True, capture_output=True).stdout
    audio = np.frombuffer(raw, dtype=np.int16).astype(np.float64)
    if audio.size == 0 or np.abs(audio).max() < 100:
        sys.exit(f"{path} is silent")
    loud = np.flatnonzero(np.abs(audio) > np.abs(audio).max() * 0.02)
    pad = RATE // 50
    audio = audio[max(0, loud[0] - pad): loud[-1] + pad]
    audio *= 23000 / np.abs(audio).max()
    fade = min(RATE // 200, audio.size // 2)
    audio[:fade] *= np.linspace(0, 1, fade)
    audio[-fade:] *= np.linspace(1, 0, fade)
    return audio.astype(np.int16)


def computer_voice(lang, text, folder):
    path = pathlib.Path(folder) / "tts.wav"
    voice = {"id": "id+f3", "en": "en-us+f3"}[lang]
    subprocess.run(["espeak-ng", "-v", voice, "-s", "145", "-p", "68", "-g", "2",
                    "-w", str(path), text], check=True)
    return load(path)


def main():
    root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--record", help="folder with your own recordings")
    parser.add_argument("--out", default=str(root / "cocorover" / "voice.h"))
    parser.add_argument("--preview", help="also save everything as one WAV to listen to")
    args = parser.parse_args()

    clips = []
    with tempfile.TemporaryDirectory() as temp:
        for lang_number, lang in enumerate(LANGS):
            for key, *texts in PHRASES:
                own = []
                if args.record:
                    own = sorted(pathlib.Path(args.record).glob(f"{lang}_{key}.*"))
                audio = load(own[0]) if own else computer_voice(lang, texts[lang_number], temp)
                if audio.size > RATE * 3:
                    sys.exit(f"{lang}_{key} is {audio.size / RATE:.1f} s long, the limit is 3 s")
                clips.append((lang, key, audio))
                print(f"{lang}_{key:7} {audio.size / RATE:4.1f} s  {'recording' if own else 'computer voice'}")

    lines = [
        "// Made by tools/make_voice.py. Do not edit by hand.",
        "// 16 kHz mono, 4-bit IMA ADPCM.",
        "#pragma once",
        "#include <Arduino.h>",
        "",
        f"#define VOICE_RATE {RATE}",
        f"#define VOICE_PHRASES {len(PHRASES)}",
        "",
        "struct VoiceClip {",
        "  const uint8_t *data;",
        "  uint32_t samples;",
        "};",
        "",
    ]
    for lang, key, audio in clips:
        data = encode(audio)
        lines.append(f"static const uint8_t VOICE_{lang}_{key}[] = {{")
        lines += ["  " + ",".join(str(b) for b in data[i:i + 24]) + "," for i in range(0, len(data), 24)]
        lines.append("};")
    lines.append("")
    lines.append("// [language][phrase], language 0 = Indonesian, 1 = English")
    lines.append("static const VoiceClip VOICE[2][VOICE_PHRASES] = {")
    for lang in LANGS:
        row = ", ".join(f"{{VOICE_{l}_{k}, {a.size}}}" for l, k, a in clips if l == lang)
        lines.append(f"  {{{row}}},")
    lines.append("};")
    pathlib.Path(args.out).write_text("\n".join(lines) + "\n")
    print(f"wrote {args.out} ({sum(a.size for _, _, a in clips) // 2 // 1024} KB of sound)")

    if args.preview:
        gap = np.zeros(RATE // 2, dtype=np.int16)
        # decode what the robot will really play, so the preview is honest
        joined = np.concatenate([part for _, _, a in clips for part in (decode(encode(a), a.size), gap)])
        with wave.open(args.preview, "wb") as out:
            out.setnchannels(1)
            out.setsampwidth(2)
            out.setframerate(RATE)
            out.writeframes(joined.tobytes())
        print(f"wrote {args.preview}")


if __name__ == "__main__":
    main()
