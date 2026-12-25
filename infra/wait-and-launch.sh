#!/bin/sh
# Wait for the G-instance vCPU quota to reach 8, then launch the workstation.
# Checks once an hour for up to 72 hours. Before launching, points the
# security group at this machine's current public IP. A failed launch (no
# capacity, say) is retried at the next check. Prints the instance id and
# public IP once it is running. Stands down if the Azure workstation exists.
#
#   infra/wait-and-launch.sh
set -u
here=$(cd "$(dirname "$0")" && pwd)
. "$here/settings.sh"
sg=$UNREALZZT_SG
need=8

say() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*"; }

point_sg_at_me() {
	ip=$(curl -s https://checkip.amazonaws.com | tr -d '[:space:]')
	[ -n "$ip" ] || return 0
	current=$(aws ec2 describe-security-groups --group-ids "$sg" \
		--query 'SecurityGroups[0].IpPermissions[0].IpRanges[0].CidrIp' --output text)
	[ "$current" = "$ip/32" ] && return 0
	say "IP changed from $current to $ip/32; updating $sg"
	for perm in tcp:8443 udp:8443 tcp:3389; do
		proto=${perm%%:*}
		port=${perm##*:}
		aws ec2 revoke-security-group-ingress --group-id "$sg" --protocol "$proto" --port "$port" --cidr "$current" >/dev/null 2>&1 || true
		aws ec2 authorize-security-group-ingress --group-id "$sg" --protocol "$proto" --port "$port" --cidr "$ip/32" >/dev/null
	done
}

existing=$(aws ec2 describe-instances --filters Name=tag:Project,Values=unrealzzt \
	Name=instance-state-name,Values=pending,running,stopping,stopped \
	--query 'Reservations[].Instances[].InstanceId' --output text)
if [ -n "$existing" ]; then
	say "a workstation already exists: $existing; not launching another"
	exit 0
fi

# The Azure workstation stands in for this one: never run both.
azure_exists() {
	. "$here/azure/env.sh"
	az_ vm show -g "$AZ_RG" -n "$AZ_VM" --query id -o tsv >/dev/null 2>&1
}

for i in $(seq 1 72); do
	if azure_exists; then
		say "the Azure workstation exists; not launching on AWS"
		exit 0
	fi
	quota=$(aws service-quotas get-service-quota --service-code ec2 --quota-code L-DB2E81BA \
		--query 'Quota.Value' --output text 2>/dev/null)
	whole=${quota%%.*}
	if [ -n "$whole" ] && [ "$whole" -ge "$need" ] 2>/dev/null; then
		say "quota is $quota; launching"
		point_sg_at_me
		if id=$(sh "$here/launch-workstation.sh" 2>&1); then
			say "launched $id; waiting for it to run"
			aws ec2 wait instance-running --instance-ids "$id"
			ip=$(aws ec2 describe-instances --instance-ids "$id" \
				--query 'Reservations[0].Instances[0].PublicIpAddress' --output text)
			say "RUNNING instance=$id ip=$ip"
			exit 0
		fi
		say "launch failed, retrying next hour: $id"
	else
		say "check $i: quota is ${quota:-unknown}, waiting"
	fi
	sleep 3600
done
say "gave up after 72 hourly checks"
exit 1
