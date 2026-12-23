#!/bin/sh
# The Azure workstation from the Mac.
#   infra/azure/vm.sh info      IP, size, power state, how to connect
#   infra/azure/vm.sh status    power state and first-boot setup progress
#   infra/azure/vm.sh start     start it (also after a Spot eviction); updates the NSG to this IP
#   infra/azure/vm.sh stop      deallocate: compute billing stops, the disk is kept
#   infra/azure/vm.sh delete    delete the whole resource group, disk included
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/env.sh"

public_ip() { az_ vm show -d -g "$AZ_RG" -n "$AZ_VM" --query publicIps -o tsv; }
power() { az_ vm get-instance-view -g "$AZ_RG" -n "$AZ_VM" --query "instanceView.statuses[?starts_with(code,'PowerState/')].displayStatus | [0]" -o tsv; }

update_nsg() {
	ip=$(curl -s https://checkip.amazonaws.com | tr -d '[:space:]')
	for r in rdp stream-player zzt-browser stream-media; do
		az_ network nsg rule update -g "$AZ_RG" --nsg-name "$AZ_VM-nsg" -n "$r" --source-address-prefixes "$ip/32" -o none
	done
	echo "network security group admits $ip"
}

case "${1:-info}" in
info)
	ip=$(public_ip)
	echo "vm: $AZ_VM ($AZ_SIZE, $AZ_PRIORITY) in $AZ_LOC, $(power)"
	echo "ip: $ip"
	echo "rdp: $ip:3389 as $AZ_ADMIN, password in $AZ_PASSWORD_FILE"
	echo "zzt browser client: http://$ip:8080"
	echo "pixel streaming player (once streaming): http://$ip"
	;;
status)
	echo "power: $(power)"
	az_ vm run-command show -g "$AZ_RG" --vm-name "$AZ_VM" --name setup --instance-view \
		--query "instanceView.{state:executionState, exit:exitCode, start:startTime, end:endTime}" -o tsv 2>/dev/null || echo "no setup run command"
	az_ vm run-command show -g "$AZ_RG" --vm-name "$AZ_VM" --name setup --instance-view \
		--query "instanceView.output" -o tsv 2>/dev/null | tail -8
	;;
start)
	update_nsg
	az_ vm start -g "$AZ_RG" -n "$AZ_VM" -o none
	"$0" info
	;;
stop)
	az_ vm deallocate -g "$AZ_RG" -n "$AZ_VM" -o none
	echo "deallocated; the disk is kept (about \$19/month)"
	;;
delete)
	az_ group delete -n "$AZ_RG" --yes
	;;
*)
	echo "usage: $0 info|status|start|stop|delete" >&2
	exit 2
	;;
esac
