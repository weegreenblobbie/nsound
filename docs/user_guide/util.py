import datetime
import os

import soundfile

import Nsound as ns

# The most samples encoded at once: libsndfile can crash on long Vorbis writes.
OGG_BLOCK = 4096


def save_ogg(wav, name, remove_wav=True):
    wavfile = f"source/_static/{name}.wav"
    oggfile = wavfile.replace(".wav", ".ogg")
    if not os.path.isfile(oggfile):
        wav >> wavfile
        samples, sample_rate = soundfile.read(wavfile, always_2d=True)
        with soundfile.SoundFile(
                oggfile, "w", sample_rate, samples.shape[1],
                format="OGG", subtype="VORBIS",
                # The best quality.
                compression_level=0.0) as ogg:
            ogg.title = name
            ogg.artist = "Nsound"
            ogg.album = ns.__version__
            ogg.date = datetime.datetime.now().strftime("%Y-%m-%d")
            ogg.comment = "https://github.com/weegreenblobbie/nsound"
            for start in range(0, len(samples), OGG_BLOCK):
                ogg.write(samples[start:start + OGG_BLOCK])
        if remove_wav:
            os.remove(wavfile)

    return f"Sample here: `{name}.ogg <_static/{name}.ogg>`_"
