#!/bin/bash
# On the pod: unpack Epic's Linux engine build, build the UnrealZZT editor
# target, run the automation tests headless, and open the editor on the
# desktop.
#   bash build.sh unpack    ~/Downloads/Linux_Unreal_Engine_5.5.4.zip -> ~/UE_5.5
#   bash build.sh build     compile UnrealZZTEditor (log: ~/work/build.log)
#   bash build.sh test      UnrealZZT automation tests, headless (log: ~/work/tests.log)
#   bash build.sh editor    open the editor on the desktop (DISPLAY :0)
set -u
ue=$HOME/UE_5.5
project=$HOME/work/unrealzzt/UnrealZZT/UnrealZZT.uproject
case "${1:-}" in
unpack)
	zip=$(ls -t "$HOME"/Downloads/Linux_Unreal_Engine_5.5*.zip 2>/dev/null | head -1)
	[ -n "$zip" ] || { echo "no engine zip in ~/Downloads"; exit 2; }
	mkdir -p "$ue"
	unzip -q -o "$zip" -d "$ue" && echo "unpacked $zip"
	# Some zips carry a top-level Linux_Unreal_Engine_* folder.
	inner=$(ls -d "$ue"/Linux_Unreal_Engine_* 2>/dev/null | head -1)
	[ -n "$inner" ] && { mv "$inner"/* "$ue"/ && rmdir "$inner"; }
	ls "$ue/Engine/Binaries/Linux/UnrealEditor" && echo "engine ready"
	;;
build)
	"$ue/Engine/Build/BatchFiles/Linux/Build.sh" UnrealZZTEditor Linux Development "-Project=$project" -WaitMutex > "$HOME/work/build.log" 2>&1
	code=$?
	grep -E "error|warning:" "$HOME/work/build.log" | grep -v "^Log file" | head -60
	tail -5 "$HOME/work/build.log"
	echo "build exit $code"
	exit $code
	;;
test)
	"$ue/Engine/Binaries/Linux/UnrealEditor-Cmd" "$project" -ExecCmds="Automation RunTests UnrealZZT;Quit" \
		-unattended -nullrhi -nosplash -nopause -stdout -FullStdOutLogOutput > "$HOME/work/tests.log" 2>&1
	grep -E "Test Completed\. Result=" "$HOME/work/tests.log" | sed 's/.*Result=/Result=/' 
	grep -E "LogAutomationController: Error" "$HOME/work/tests.log" | head -20
	;;
editor)
	DISPLAY=:0 nohup "$ue/Engine/Binaries/Linux/UnrealEditor" "$project" -vulkan > "$HOME/work/editor.log" 2>&1 &
	echo "editor starting on the desktop; first open compiles shaders"
	;;
*)
	echo "usage: $0 unpack|build|test|editor"; exit 2 ;;
esac
