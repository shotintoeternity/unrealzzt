#!/bin/bash
# On the pod: unpack Epic's Linux engine build, build the UnrealZZT editor
# target, run the automation tests headless, and open the editor on the
# desktop.
#   bash build.sh unpack    ~/Downloads/Linux_Unreal_Engine_5.5.4.zip -> ~/UE_5.5
#   bash build.sh build     compile UnrealZZTEditor (log: ~/work/build.log)
#   bash build.sh test      UnrealZZT automation tests, headless (log: ~/work/tests.log)
#   bash build.sh editor    open the editor on the desktop (DISPLAY :0)
#   bash build.sh package   cook and package the game for Linux into ~/work/package
#                           (log: ~/work/package.log), which starts in seconds
#   bash build.sh play      start the packaged game on the desktop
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
package)
	"$ue/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun "-project=$project" -platform=Linux -clientconfig=Development \
		-build -cook -stage -pak -iostore -archive "-archivedirectory=$HOME/work/package" \
		-unattended -utf8output -nop4 -nocompileeditor > "$HOME/work/package.log" 2>&1
	code=$?
	grep -E "Error:|error:" "$HOME/work/package.log" | head -20
	tail -3 "$HOME/work/package.log"
	echo "package exit $code"
	exit $code
	;;
quick)
	# After a code-only change: compile and restage the content the last
	# package cooked, without cooking again, into an archive on local disk.
	out=/local/package
	[ -d /local ] || out="$HOME/work/package"
	"$ue/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun "-project=$project" -platform=Linux -clientconfig=Development \
		-build -skipcook -stage -pak -iostore -archive "-archivedirectory=$out" \
		-unattended -utf8output -nop4 -nocompileeditor > "$HOME/work/package.log" 2>&1
	code=$?
	grep -E "Error:|error:" "$HOME/work/package.log" | head -20
	tail -3 "$HOME/work/package.log"
	echo "package exit $code"
	exit $code
	;;
play)
	game=/local/package/Linux/UnrealZZT.sh
	[ -f "$game" ] || game=$(ls "$HOME"/work/package/Linux/UnrealZZT.sh 2>/dev/null)
	[ -n "$game" ] || { echo "no package; run build.sh package"; exit 2; }
	DISPLAY=:0 LD_LIBRARY_PATH=/usr/local/lib:${LD_LIBRARY_PATH:-} nohup "$game" -vulkan -windowed -ResX=1600 -ResY=1000 -WinX=0 -WinY=40 \
		> "$HOME/work/play.log" 2>&1 &
	echo "packaged game starting"
	;;
editor)
	DISPLAY=:0 nohup "$ue/Engine/Binaries/Linux/UnrealEditor" "$project" -vulkan > "$HOME/work/editor.log" 2>&1 &
	echo "editor starting on the desktop; first open compiles shaders"
	;;
*)
	echo "usage: $0 unpack|build|test|package|quick|play|editor"; exit 2 ;;
esac
