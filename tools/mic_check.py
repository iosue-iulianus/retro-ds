#!/usr/bin/env python3
"""The microphone's rules, checked in the source (#268; docs/MENUS.md, Blow on the cartridge).
The owner's, Dec 28, 2026, and nobody loosens one without the owner:

    No saved recordings whatsoever on the device
    Recording cleared out of memory when finished
    mics are disabled any other time in the app - no exceptions
    No network traffic whatsoever

    tools/mic_check.py          the check (exit 1, saying what's wrong and where)
    tools/mic_check.py test     its self-test: each thing it's there for, done on purpose

Fails when:
  - a file but src/mic.c names a way to record, in RetroDS's own C, Java or manifest (Android's
    recorders, a sound device opened for capture, a core's microphone, the permission);
  - src/mic.c includes or calls anything not on the lists here (so nothing that writes a file,
    sends or logs), or closes the microphone without the sound zeroed first;
  - what it heard (mic_blown, mic_strength) is asked for outside src/blow.c, or is on a line there
    that logs or keeps something in a release;
  - something but src/blow.c opens it;
  - a request to the network is made outside the gate (src/netgate.h), or by a file not known here.
"""
import functools
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

RECORDS = [
    r"\bAudioRecord\w*", r"\bMediaRecorder\w*", r"\bAudioPlaybackCapture\w*", r"\bMediaProjection\w*", r"\bAAudio\w*", r"\bAAUDIO_\w+", r"\baaudio\b",
    r"\bSLRecord\w*", r"\bSLAudioRecorder\w*", r"\bSL_IID_RECORD\b", r"\bCreateAudioRecorder\b", r"\bSL_IODEVICE_AUDIOINPUT\b",
    r"\bRECORD_AUDIO\b", r"\bCAPTURE_AUDIO\w*", r"\bRECORD_SOUND\w*", r"\bRECOGNIZE_SPEECH\b", r"\bSpeechRecognizer\b", r"\bSoundTrigger\w*",
    r"GET_MICROPHONE_INTERFACE", r"\bretro_microphone\w*", r"\bSDL_DequeueAudio\b", r"\bsnd_pcm_\w+", r"\bpa_(?:simple|stream)_\w+", r"\b(?:arecord|parec|parecord|pw-record)\b",
    r"\bSDL_OpenAudioDevice\s*\([^,()]+,(?!\s*0\s*,)[^,]+,",      # (its second argument: 0 plays)
    r"\bSDL_GetNumAudioDevices\s*\((?!\s*0\s*\))",
]
# (one of these is in each of those, and in NETWORK's)
WORDS = ["Record", "RECORD", "record", "Capture", "CAPTURE", "Projection", "AAudio", "AAUDIO", "aaudio", "AUDIOINPUT", "Recognizer", "RECOGNIZE", "SoundTrigger",
         "MICROPHONE", "microphone", "SDL_Dequeue", "snd_pcm", "pa_s", "parec", "SDL_OpenAudioDevice", "SDL_GetNumAudio"]
NET_WORDS = ["HttpURL", "openConnection", "java.net", "WebView", "DownloadManager", "OkHttp", "socket", "getaddrinfo", "gethostbyname", "easy_perform", '"curl"', "httpClass"]
# where one of those has to be, and how many times
ELSEWHERE = {
    "android/app/src/main/AndroidManifest.xml": {"RECORD_AUDIO": 1},
    "android/app/src/main/cpp/CMakeLists.txt": {"aaudio": 1},
}
MIC = "src/mic.c"
INCLUDES = {"mic.h", "netgate.h", "android.h", "SDL_system.h", "aaudio/AAudio.h", "dlfcn.h", "math.h", "pthread.h", "stdatomic.h", "string.h", "time.h"}
CALLS = set("""
    if while for return sizeof defined
    atomic_store atomic_load atomic_thread_fence memcpy strcmp nanosleep clock_gettime
    sqrtf cosf logf log10f expf fmaxf fminf
    pthread_create pthread_detach dlsym preset
    net_quiet android_allowed android_audio_property SDL_AndroidRequestPermission
    AAudio_createStreamBuilder AAudioStreamBuilder_setDirection AAudioStreamBuilder_setFormat AAudioStreamBuilder_setChannelCount
    AAudioStreamBuilder_setSampleRate AAudioStreamBuilder_setPerformanceMode AAudioStreamBuilder_openStream AAudioStreamBuilder_delete
    AAudioStream_getSampleRate AAudioStream_getChannelCount AAudioStream_getFormat AAudioStream_requestStart AAudioStream_requestStop
    AAudioStream_read AAudioStream_close
    forget piece begin ask_thread listen_thread open_stream
    mic_on mic_blown mic_strength mic_answer mic_there mic_allowed mic_ask mic_open mic_close mic_close_now mic_front mic_test mic_test_hear
    """.split())
# the network: who may, what in them asks, and what has to be right before it
NETWORK = [r"\bHttpURLConnection\b", r"\bopenConnection\b", r"\bjava\.net\.\w*(?:Socket|Channel)\w*", r"\bWebView\b", r"\bDownloadManager\b", r"\bOkHttp\w*",
           r"\bsocket\s*\(", r"\bgetaddrinfo\b", r"\bgethostbyname\b", r"\beasy_perform\s*\(", r'"curl"', r"\bCallStaticObjectMethod\s*\(\s*env\s*,\s*httpClass"]
NETWORKS = {"src/http.c", "src/ra.c", "src/vmupro.c", "src/android.c", "android/app/src/main/java/io/github/iosue_iulianus/retrods/Http.java"}
GATED = {   # in the file, each of these (every place it is) has net_begin on its line or in the function before it
    "src/android.c": [r"CallStaticObjectMethod\s*\(\s*env\s*,\s*httpClass"],
    "src/http.c": [r"(?<!int )\bcurl_program\s*\(\s*url", r"(?<!int )\blibcurl_get\s*\(\s*url"],
    "src/ra.c": [r"(?<!void )\brun_job\s*\("],
    "src/vmupro.c": [r"(?<!bool )\bask_now\s*\(", r"(?<!bool )\bconnect_now\s*\(", r"(?<!bool )\bfind_now\s*\("],
}


@functools.lru_cache(None)
def bare(text, name):
    """the text with its comments blank, line for line"""
    blank = lambda m: re.sub(r"[^\n]", " ", m.group(0))
    if name.endswith((".xml",)):
        return re.sub(r"<!--.*?-->", blank, text, flags=re.S)
    if name.endswith((".txt", ".gradle")):
        return re.sub(r"#[^\n]*", blank, text) if name.endswith(".txt") else text
    return re.sub(r'"(?:\\.|[^"\\\n])*"|/\*.*?\*/|//[^\n]*', lambda m: m.group(0) if m.group(0)[0] == '"' else blank(m), text, flags=re.S)


def read():
    files = {}
    for top in ("src", "android"):
        for at, dirs, names in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [d for d in dirs if d not in ("build", ".gradle", ".cxx")]
            for n in names:
                if n != "libretro.h" and n.endswith((".c", ".h", ".cpp", ".java", ".kt", ".xml", ".txt", ".gradle")):
                    # (libretro.h, not ours, only declares what emu.c answers)
                    p = os.path.join(at, n)
                    files[os.path.relpath(p, ROOT)] = open(p, encoding="utf-8", errors="replace").read()
    return files


@functools.lru_cache(None)
def found_in(text, name, network):
    if not any(w in text for w in (NET_WORDS if network else WORDS)):
        return []       # (45 MB of pictures as numbers: not looked at closer)
    t = bare(text, name)
    return [(t.count("\n", 0, m.start()) + 1, m.group(0)) for r in (NETWORK if network else RECORDS) for m in re.finditer(r, t)]


def check(files):
    bad = []
    # (the C and Java files this check reads itself: those that say mic_, and the ones it names)
    text = {n: bare(t, n) if "mic_" in t or n in NETWORKS or n in ELSEWHERE or n == MIC else t for n, t in files.items()}
    line = lambda t, at: t.count("\n", 0, at) + 1
    if MIC not in text:
        return ["%s isn't there" % MIC]
    for n, t in sorted(text.items()):
        if n == MIC:
            continue
        found = found_in(files[n], n, False)
        for word, times in ELSEWHERE.get(n, {}).items():
            its = [f for f in found if f[1] == word]
            if len(its) != times:
                bad.append("%s: %s is there %d times, not %d" % (n, word, len(its), times))
            found = [f for f in found if f[1] != word]
        bad += ["%s:%d: a way to record outside %s: %s" % (n, l, MIC, w) for l, w in found]
        for m in re.finditer(r"\bmic_(?:open|ask|blown|strength)\s*\(", t):
            if n not in ("src/blow.c", "src/mic.h"):
                bad.append("%s:%d: only src/blow.c may use %s" % (n, line(t, m.start()), m.group(0).strip("( ")))
        if n not in NETWORKS:
            bad += ["%s:%d: the network, in a file this check doesn't know (put it behind src/netgate.h, then here): %s" % (n, l, w) for l, w in found_in(files[n], n, True)]
    # the microphone's own file
    t = text[MIC]
    for m in re.finditer(r'#\s*include\s*[<"]([^>"]+)[>"]', t):
        if m.group(1) not in INCLUDES:
            bad.append("%s:%d: includes %s, not on this check's list" % (MIC, line(t, m.start()), m.group(1)))
    code = re.sub(r"^\s*#[^\n]*", lambda m: " " * len(m.group(0)), re.sub(r'"(?:\\.|[^"\\\n])*"', '""', t), flags=re.M)
    for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", code):
        if m.group(1) not in CALLS and m.group(1) not in ("void", "bool"):
            bad.append("%s:%d: calls %s, not on this check's list: may it save, send or log what was heard?" % (MIC, line(code, m.start()), m.group(1)))
    if re.search(r"\basm\b|\bsyscall\b", code):
        bad.append("%s: assembly or a system call" % MIC)
    listen = re.search(r"listen_thread\(void\* arg\) \{(.*?)\n\}", t, re.S)
    listen = listen.group(1) if listen else ""
    closes = [m.start() for m in re.finditer(r"AAudioStream_close\s*\(", listen)]
    if len(closes) != 1 or not re.search(r"AAudioStream_requestStop\s*\([^;]*;\s*forget\(\);\s*AAudioStream_close", listen):
        bad.append("%s: the sound has to be zeroed (forget) between the microphone's stop and its close" % MIC)
    if not re.search(r"OPEN_AT_MOST\)\s*break", listen) or not re.search(r"while \(started && !atomic_load\(&closing\) && !atomic_load\(&away\)\)", listen):
        bad.append("%s: it has to close by itself after OPEN_AT_MOST, when told to, and when RetroDS isn't in front" % MIC)
    if not re.search(r"p\[i\] = 0", t) or "volatile" not in t:
        bad.append("%s: forget doesn't zero the sound" % MIC)
    for m in re.finditer(r"bool mic_open\(void\) \{\n([^\n]*)", t):
        if not all(w in m.group(1) for w in ("away", "mic_allowed()", "net_quiet()", "return false")):
            bad.append("%s:%d: mic_open has to refuse unless RetroDS is in front, it's allowed and the network is quiet" % (MIC, line(t, m.start())))
    # what it heard, in the scene (TOLD is only in the desktop build, whose sound is made up)
    blow = text.get("src/blow.c", "")
    if not re.search(r"#ifndef __ANDROID__(?:(?!#endif).)*#define TOLD\(\.\.\.\) fprintf(?:(?!#endif).)*#else(?:(?!#endif).)*#define TOLD\(\.\.\.\) \(\(void\) 0\)", blow, re.S):
        bad.append("src/blow.c: TOLD has to be nothing on Android")
    for i, l in enumerate(blow.split("\n"), 1):
        if re.search(r"\b(?:mic_blown|mic_strength|S\.hard|S\.now)\b", l) and re.search(r"printf|\bkeep\(|kv_set|fwrite|fputs|ui_osd|log", l):
            bad.append("src/blow.c:%d: what the microphone heard, logged or kept" % i)
    # every request through the gate
    for n, asks in GATED.items():
        t = text.get(n, "")
        for r in asks:
            places = list(re.finditer(r, t))
            if not places:
                bad.append("%s: nothing like %s any more: this check needs its new name" % (n, r))
            for m in places:
                top = t.rfind("\n}\n", 0, m.start())
                same = t[t.rfind("\n", 0, m.start()):m.start()]
                if "net_begin()" not in (same if n == "src/ra.c" else t[top:m.start()]):
                    bad.append("%s:%d: a request that doesn't go through net_begin" % (n, line(t, m.start())))
    return bad


def self_test():
    good = read()
    ok = not check(good)
    print("%s the source as it is" % ("ok  " if ok else "FAIL"))
    java = "android/app/src/main/java/io/github/iosue_iulianus/retrods/RetroDsActivity.java"
    after = lambda s: lambda t: t + "\n" + s + "\n"
    swap = lambda a, b: lambda t: t.replace(a, b)
    wrong = [
        ("Java records", java, after("class X { android.media.AudioRecord r; }")),
        ("a device opened for capture", "src/sound.c", after("void x(void) { SDL_OpenAudioDevice(NULL, 1, &want, &have, 0); }")),
        ("AAudio in another file", "src/clip.c", after("static void x(void) { AAudio_createStreamBuilder(&b); }")),
        ("a core given a microphone", "src/emu.c", after("case RETRO_ENVIRONMENT_GET_MICROPHONE_INTERFACE: return true;")),
        ("the permission asked elsewhere", "src/main.c", after('void x(void) { SDL_AndroidRequestPermission("android.permission.RECORD_AUDIO"); }')),
        ("a file written", MIC, after('static void x(void) { fopen("x", "wb"); }')),
        ("a line logged", MIC, after('static void x(void) { fprintf(stderr, "%d", heard.in[0]); }')),
        ("sent", MIC, after("static void x(void) { send(1, heard.in, 2, 0); }")),
        ("another include", MIC, swap("#include <math.h>", "#include <math.h>\n#include <stdio.h>")),
        ("closed before it's zeroed", MIC, swap("		forget(); /* (before it closes: the rule) */\n", "")),
        ("never closing by itself", MIC, swap("if (now.tv_sec - from.tv_sec >= OPEN_AT_MOST) break;", "")),
        ("open with the network on", MIC, swap(" || !net_quiet()", "")),
        ("opened by another file", "src/game.c", after("static void x(void) { mic_open(); }")),
        ("the strength logged", "src/blow.c", after('static void x(void) { fprintf(stderr, "%f", mic_strength()); }')),
        ("told on Android", "src/blow.c", swap("#define TOLD(...) ((void) 0)", "#define TOLD(...) fprintf(stderr, __VA_ARGS__)")),
        ("a request round the gate", "src/android.c", swap("|| !net_begin()) return -1;", ") return -1;")),
        ("an achievements request round it", "src/ra.c", swap("if (net_begin()) run_job(j), net_end();", "run_job(j);")),
        ("a socket somewhere new", "src/bezel.c", after("static void x(void) { socket(1, 2, 3); }")),
    ]
    for what, n, change in wrong:
        new = change(good[n])
        caught = new != good[n] and bool(check({**good, n: new}))
        print("%s %s" % ("ok  " if caught else "FAIL", what))
        ok = ok and caught
    for what, n, change in [("a comment that names one", "src/clip.c", after("/* not AudioRecord's */")), ("a device that plays", "src/sound.c", after("void x(void) { SDL_OpenAudioDevice(NULL, 0, &want, &have, 0); }"))]:
        fine = not check({**good, n: change(good[n])})
        print("%s %s is fine" % ("ok  " if fine else "FAIL", what))
        ok = ok and fine
    return ok


if __name__ == "__main__":
    if sys.argv[1:] == ["test"]:
        sys.exit(0 if self_test() else 1)
    if sys.argv[1:]:
        sys.exit(__doc__)
    wrong = check(read())
    print("\n".join(wrong) if wrong else "the microphone's rules hold: only src/mic.c can open one, and nothing it hears can leave it")
    sys.exit(1 if wrong else 0)
