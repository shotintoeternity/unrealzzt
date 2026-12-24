#!/bin/bash
# Copy the engine's Starter Content into the project, where the photoreal look
# loads its textures, props and fire from. It ships with every engine install
# (Samples/StarterContent), so it is copied there rather than kept in git.
set -eu
PROJECT=${1:-$HOME/work/unrealzzt/UnrealZZT}
ENGINE_SAMPLES=${2:-$HOME/UE_5.5-network/Samples/StarterContent/Content/StarterContent}
if [ -d "$PROJECT/Content/StarterContent" ]; then
	echo "starter content already in place"
	exit 0
fi
if [ ! -d "$ENGINE_SAMPLES" ]; then
	echo "no Starter Content at $ENGINE_SAMPLES" >&2
	exit 1
fi
cp -r "$ENGINE_SAMPLES" "$PROJECT/Content/StarterContent"
echo "starter content copied"
