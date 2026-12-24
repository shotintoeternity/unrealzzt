#!/bin/bash
# Fetch the creature models (CC0, from OpenGameArt; see CREDITS.md), turn
# each into a named FBX with Blender, and import them into /Game/Creatures,
# where the photoreal look finds them. They are not kept in git.
set -eu
REPO=${1:-$HOME/work/unrealzzt}
P=$REPO/UnrealZZT
M=$HOME/work/models
mkdir -p $M/src $M/out
cd $M/src
for f in tiger.zip Bear.7z Shark.7z Slime_1.zip cat.zip; do
	[ -s $f ] || curl -sfL -o $f https://opengameart.org/sites/default/files/$f
done
[ -s human.zip ] || curl -sfL -o human.zip "https://opengameart.org/sites/default/files/Animated%20Human%20by%20%40Quaternius_0.zip"
[ -s eyebot.zip ] || curl -sfL -o eyebot.zip "https://opengameart.org/sites/default/files/Robot_eye.zip"
[ -s robot.zip ] || curl -sfL -o robot.zip "https://opengameart.org/sites/default/files/Animated%20Robot%20-%20Oct%202018.zip"
for f in *.zip; do unzip -oq "$f" -d "${f%.*}"; done
for f in *.7z; do 7z x -y -o"${f%.*}" "$f" > /dev/null; done
if [ ! -x $M/blender/blender ]; then
	curl -sfL -o /tmp/blender.tar.xz https://download.blender.org/release/Blender4.2/blender-4.2.3-linux-x64.tar.xz
	mkdir -p $M/blender && tar -xJf /tmp/blender.tar.xz -C $M/blender --strip-components=1
fi
conv() { $M/blender/blender -b "$M/src/$1" --python $REPO/tools/blend_to_fbx.py -- "$M/out/$2.fbx"; }
conv tiger/tiger.blend Tiger
conv cat/cat_2-80.blend Lion
conv Bear/Bear.blend Bear
conv Shark/Shark-NEW.blend Shark
cp $M/src/Slime_1/Slime.fbx $M/out/Slime.fbx
# The animated ones are posed on their idle animation, not left in a T-pose.
pose() { $M/blender/blender -b --python $REPO/tools/pose_fbx.py -- "$M/src/$1" "$M/out/$2.fbx"; }
pose "human/Animated Human by @Quaternius/FBX/Animated Human.fbx" Ruffian
pose "robot/Animated Robot - Oct 2018/FBX/Robot.fbx" Pusher
cp $M/src/eyebot/Robot_Eye.fbx $M/out/SpinningGun.fbx
$HOME/UE_5.5/Engine/Binaries/Linux/UnrealEditor-Cmd $P/UnrealZZT.uproject -run=pythonscript \
	-script="$REPO/tools/import_creatures.py $M/out" -unattended -nullrhi -nosplash
ls $P/Content/Creatures
