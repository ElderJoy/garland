# PlatformIO post-build step: firmware.bin.gz next to firmware.bin. The ESP8266 boot loader
# unpacks gzip images, so a compressed file is what fits the Wi-Fi update space on 1 MB flash.
import gzip

Import("env")  # noqa: F821


def make_gz(source, target, env):
    path = str(target[0])
    with open(path, "rb") as f, open(path + ".gz", "wb") as out:
        out.write(gzip.compress(f.read(), compresslevel=9, mtime=0))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", make_gz)  # noqa: F821
