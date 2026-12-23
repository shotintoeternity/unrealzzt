#!/bin/sh
# Run PowerShell on the workstation and print what it printed, on whichever
# cloud it is running: AWS through SSM Run Command, Azure through
# az vm run-command. Usage: infra/remote.sh 'Get-ChildItem C:\work'  (or a .ps1)
# Exit status follows the remote script's. UNREALZZT_CLOUD=aws|azure picks
# one when both are up.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
script=$1
[ -f "$script" ] && script=$(cat "$script")
timeout=${REMOTE_TIMEOUT:-3600}

aws_instance() {
	aws ec2 describe-instances --region us-east-1 \
		--filters Name=tag:Project,Values=unrealzzt Name=instance-state-name,Values=running \
		--query 'Reservations[].Instances[].InstanceId' --output text 2>/dev/null
}

run_aws() {
	id=$1
	params=$(python3 -c 'import json,sys; print(json.dumps({"commands": [sys.argv[1]], "executionTimeout": [sys.argv[2]]}))' "$script" "$timeout")
	cmd=$(aws ssm send-command --region us-east-1 --instance-ids "$id" \
		--document-name AWS-RunPowerShellScript --parameters "$params" \
		--timeout-seconds 600 --query Command.CommandId --output text)
	while :; do
		status=$(aws ssm get-command-invocation --region us-east-1 --command-id "$cmd" --instance-id "$id" \
			--query Status --output text 2>/dev/null || echo Pending)
		case $status in Pending | InProgress | Delayed) sleep 5 ;; *) break ;; esac
	done
	aws ssm get-command-invocation --region us-east-1 --command-id "$cmd" --instance-id "$id" \
		--query '[StandardOutputContent,StandardErrorContent]' --output text
	[ "$status" = Success ]
}

run_azure() {
	. "$here/azure/env.sh"
	# The script runs from a file so its own `exit` codes are kept; the
	# wrapper prints the code last, since run-command reports no exit status.
	b64=$(printf '%s' "$script" | python3 -c 'import base64,sys; print(base64.b64encode(sys.stdin.buffer.read()).decode())')
	wrapper="\$s = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('$b64'))
Set-Content -Path C:\\setup\\remote.ps1 -Value \$s
powershell -ExecutionPolicy Bypass -File C:\\setup\\remote.ps1
Write-Output \"__EXIT__:\$LASTEXITCODE\""
	out=$(az_ vm run-command invoke -g "$AZ_RG" -n "$AZ_VM" --command-id RunPowerShellScript \
		--scripts "$wrapper" --query "value[].message" -o tsv)
	printf '%s\n' "$out" | grep -v '^__EXIT__:'
	code=$(printf '%s\n' "$out" | sed -n 's/^__EXIT__:\([0-9-]*\).*/\1/p' | tail -1)
	[ "${code:-1}" = 0 ]
}

azure_running() {
	. "$here/azure/env.sh"
	[ "$(az_ vm get-instance-view -g "$AZ_RG" -n "$AZ_VM" \
		--query "instanceView.statuses[?starts_with(code,'PowerState/')].code | [0]" -o tsv 2>/dev/null)" = PowerState/running ]
}

case "${UNREALZZT_CLOUD:-}" in
aws) id=$(aws_instance); [ -n "$id" ] || { echo "no running AWS workstation" >&2; exit 2; }; run_aws "$id" ;;
azure) azure_running || { echo "the Azure workstation is not running" >&2; exit 2; }; run_azure ;;
*)
	id=$(aws_instance)
	if [ -n "$id" ]; then run_aws "$id"
	elif azure_running; then run_azure
	else echo "no running workstation on AWS or Azure" >&2; exit 2
	fi
	;;
esac
