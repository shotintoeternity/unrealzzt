#!/bin/sh
# Create the Azure Windows GPU workstation: resource group, network security
# group open to this Mac's IP only (RDP 3389, the Pixel Streaming player on
# 80, the ZZT browser client on 8080, and UDP for the stream's WebRTC media),
# the VM (Spot by default, deallocated rather than deleted on eviction), the
# NVIDIA driver extension, a nightly auto-shutdown, and first-boot setup
# (azure/setup.ps1) started as an asynchronous run command.
# The admin password is generated and kept in ~/.ssh/unrealzzt-azure-admin.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/env.sh"

if az_ vm show -g "$AZ_RG" -n "$AZ_VM" >/dev/null 2>&1; then
	echo "$AZ_VM already exists; use infra/azure/vm.sh start" >&2
	exit 1
fi
ip=$(curl -s https://checkip.amazonaws.com | tr -d '[:space:]')
[ -n "$ip" ] || { echo "cannot find this Mac's public IP" >&2; exit 2; }

if [ ! -s "$AZ_PASSWORD_FILE" ]; then
	# 24 characters with every class Azure asks for.
	pw="Zz$(openssl rand -base64 18 | tr -d '/+=' | cut -c1-18)9!"
	umask 077
	printf '%s\n' "$pw" > "$AZ_PASSWORD_FILE"
fi
pw=$(cat "$AZ_PASSWORD_FILE")

az_ group create -n "$AZ_RG" -l "$AZ_LOC" --tags project=unrealzzt -o none
az_ network nsg create -g "$AZ_RG" -n "$AZ_VM-nsg" -o none
rule() { # name priority protocol ports
	az_ network nsg rule create -g "$AZ_RG" --nsg-name "$AZ_VM-nsg" -n "$1" --priority "$2" \
		--access Allow --direction Inbound --protocol "$3" --source-address-prefixes "$ip/32" \
		--destination-port-ranges "$4" -o none
}
rule rdp 100 Tcp 3389
rule stream-player 110 Tcp 80
rule zzt-browser 120 Tcp 8080
rule stream-media 130 Udp '*'

spot=""
[ "$AZ_PRIORITY" = Spot ] && spot="--priority Spot --eviction-policy Deallocate --max-price -1"
# shellcheck disable=SC2086
az_ vm create -g "$AZ_RG" -n "$AZ_VM" -l "$AZ_LOC" \
	--image MicrosoftWindowsServer:WindowsServer:2022-datacenter-g2:latest \
	--size "$AZ_SIZE" $spot \
	--admin-username "$AZ_ADMIN" --admin-password "$pw" \
	--os-disk-size-gb 256 --storage-sku StandardSSD_LRS \
	--nsg "$AZ_VM-nsg" --public-ip-sku Standard \
	--tags project=unrealzzt -o none
echo "vm created"

az_ vm extension set -g "$AZ_RG" --vm-name "$AZ_VM" \
	--publisher Microsoft.HpcCompute --name NvidiaGpuDriverWindows -o none
echo "nvidia driver extension installed"

# Deallocate every night at 02:00 in UTC+7 (19:00 UTC), in case it is left on.
az_ vm auto-shutdown -g "$AZ_RG" -n "$AZ_VM" --time 1900 -o none

src=$(aws s3 presign s3://unrealzzt-handoff-EXAMPLE/src/unrealzzt.zip --expires-in 86400)
srv=$(aws s3 presign s3://unrealzzt-handoff-EXAMPLE/src/zzt-server-windows.zip --expires-in 86400)
az_ vm run-command create -g "$AZ_RG" --vm-name "$AZ_VM" --name setup --location "$AZ_LOC" \
	--async-execution true --timeout-in-seconds 10800 \
	--script "$(cat "$here/setup.ps1")" \
	--parameters "SrcUrl=$src" "ServerUrl=$srv" -o none
echo "first-boot setup started (30 to 60 minutes); infra/azure/vm.sh status shows progress"
"$here/vm.sh" info
