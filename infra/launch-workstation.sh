#!/bin/sh
# Launch the Windows GPU workstation in us-east-1. Prints the instance id.
# Needs: key pair, security group and instance profile named
# unrealzzt-workstation (see infra/README.md), and G-instance vCPU quota >= 8.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/settings.sh"
userdata=$(mktemp)
trap 'rm -f "$userdata"' EXIT
sed "s/@BUCKET@/$UNREALZZT_BUCKET/g" "$here/workstation-userdata.ps1" > "$userdata"
aws ec2 run-instances \
  --region us-east-1 \
  --image-id resolve:ssm:/aws/service/ami-windows-latest/Windows_Server-2022-English-Full-Base \
  --instance-type g5.2xlarge \
  --key-name unrealzzt-workstation \
  --security-group-ids "$UNREALZZT_SG" \
  --iam-instance-profile Name=unrealzzt-workstation \
  --block-device-mappings 'DeviceName=/dev/sda1,Ebs={VolumeSize=300,VolumeType=gp3,DeleteOnTermination=true}' \
  --instance-initiated-shutdown-behavior stop \
  --metadata-options HttpTokens=required \
  --user-data "file://$userdata" \
  --tag-specifications \
    'ResourceType=instance,Tags=[{Key=Name,Value=unrealzzt-workstation},{Key=Project,Value=unrealzzt}]' \
    'ResourceType=volume,Tags=[{Key=Name,Value=unrealzzt-workstation},{Key=Project,Value=unrealzzt}]' \
  --query 'Instances[0].InstanceId' --output text
