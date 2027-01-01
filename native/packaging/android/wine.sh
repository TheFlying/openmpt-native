#!/bin/bash
# Puts those parts of Wine for Android that plugins can need into a folder: wine.sh <archive> <android abi> <target>
# The result has wine/ for the assets of the package, and libs/<abi>/ for the server of Wine. Android only starts
# programs that come from there.
set -euo pipefail
archive=$1 abi=$2 target=$3
case $abi in x86_64) processor=x86_64 ;; arm64-v8a) processor=aarch64 ;; esac

mkdir -p "$target/wine/lib/wine" "$target/wine/share" "$target/libs/$abi"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
tar -xf "$archive" -C "$temp" --no-same-owner
mv "$temp/share/wine" "$target/wine/share/"
mv "$temp/lib/wine/$processor-"{unix,windows} "$target/wine/lib/wine/"
mv "$temp/bin/wineserver" "$target/libs/$abi/libwineserver.so"

cd "$target/wine/lib/wine/$processor-unix"
rm -f wine* *.a lsteamclient.so opencl.so winealsa.so winebth.so winebus.so winedmo.so winegstreamer.so winepulse.so wineps.so winevulkan.so winex11.so
cd "../$processor-windows"
rm -rf *.a *.tlb *.msstyles icu*68.dll lsteamclient.dll mshtml.dll d3dx*.dll d3dcompiler_3[3-8].dll d3dcompiler_40.dll d3dcompiler_41.dll \
	d3dcompiler_42.dll winegstreamer.dll wineps.drv winex11.drv winealsa.drv winepulse.drv x3daudio*.dll xactengine*.dll xapofx*.dll \
	msxml.dll msxml2.dll msxml4.dll mf.dll mfmediaengine.dll mfplay.dll mfreadwrite.dll mfsrcsnk.dll mfasfsrcsnk.dll mfh264enc.dll mfmp4srcsnk.dll winsqlite3.dll dm*.dll dplay*.dll dpnet.dll dpwsockx.dll dpvoice.dll quartz.dll qcap.dll qedit.dll \
	d3d8*.dll ddraw.dll ddrawex.dll d3dim*.dll d3drm.dll wmp*.dll wmvcore.dll ieframe.dll jscript*.dll vbscript.dll scrrun.dll *.cpl *.ax *.acm *.ocx \
	windows.*.dll wuapi.dll wbem*.dll twain_32.dll sane.ds gphoto2.ds *.com winedbg* opencl.dll vulkan-1.dll winevulkan.dll evr.dll \
	*.sys xaudio2_*.dll tapi32.dll webservices.dll
# What a new folder for Windows is made with, and the services that other parts ask for
for program in *.exe; do
	case $program in
		cmd.exe | conhost.exe | explorer.exe | plugplay.exe | reg.exe | regsvr32.exe | rpcss.exe | rundll32.exe | services.exe | start.exe | svchost.exe | wineboot.exe | winedevice.exe) ;;
		*) rm "$program" ;;
	esac
done

# The server has a fixed folder for its tables with letters. Cannot be longer than the old one.
python3 -I - "$target/libs/$abi/libwineserver.so" <<'P'
import re, sys
new = b"/data/data/com.github.theflying.openmptnative/files/nls\0"
data, count = re.subn(rb"/[!-~]*/share/wine/nls\0", lambda m: m[0] if m[0].startswith(b"/usr/") else new.ljust(len(m[0]), b"\0"), open(sys.argv[1], "rb").read())
assert data.count(new) == 1
open(sys.argv[1], "r+b").write(data)
P
