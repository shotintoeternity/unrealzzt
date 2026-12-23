#!/bin/sh
# Run PowerShell on the workstation through SSM Run Command and print what it
# printed. Usage: infra/remote.sh 'Get-ChildItem C:\work'   (or a .ps1 file)
# Exit status follows the remote command's.
set -eu
script=$1
[ -f "$script" ] && script=$(cat "$script")
timeout=${REMOTE_TIMEOUT:-3600}
id=$(aws ec2 describe-instances --region us-east-1 \
  --filters Name=tag:Project,Values=unrealzzt Name=instance-state-name,Values=running \
  --query 'Reservations[].Instances[].InstanceId' --output text)
[ -n "$id" ] || { echo "no running unrealzzt instance" >&2; exit 2; }
params=$(python3 -c 'import json,sys; print(json.dumps({"commands": [sys.argv[1]], "executionTimeout": [sys.argv[2]]}))' "$script" "$timeout")
cmd=$(aws ssm send-command --region us-east-1 --instance-ids "$id" \
  --document-name AWS-RunPowerShellScript --parameters "$params" \
  --timeout-seconds 600 --query Command.CommandId --output text)
while :; do
  status=$(aws ssm get-command-invocation --region us-east-1 --command-id "$cmd" --instance-id "$id" \
    --query Status --output text 2>/dev/null || echo Pending)
  case $status in Pending|InProgress|Delayed) sleep 5 ;; *) break ;; esac
done
aws ssm get-command-invocation --region us-east-1 --command-id "$cmd" --instance-id "$id" \
  --query '[StandardOutputContent,StandardErrorContent]' --output text
[ "$status" = Success ]
