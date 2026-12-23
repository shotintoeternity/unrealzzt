# Windows GPU workstation

One `g5.2xlarge` (8 vCPU, 32 GB RAM, NVIDIA A10G 24 GB) running Windows Server
2022 in `us-east-1`, for UE 5.5 editor work over NICE DCV and, later, Pixel
Streaming tests.

## Resources (all tagged `Project=unrealzzt`)

| Resource | Name / id |
|---|---|
| Key pair | `unrealzzt-workstation` (private key `~/.ssh/unrealzzt-workstation.pem`, used only to decrypt the Administrator password) |
| Security group | `sg-EXAMPLE`: DCV 8443 tcp/udp and RDP 3389 from one IP |
| IAM role + instance profile | `unrealzzt-workstation`: `s3:GetObject` on `dcv-license.us-east-1/*` only (the DCV license check on EC2) |
| Instance | `unrealzzt-workstation`, launched by `launch-workstation.sh` |

## First boot

`workstation-userdata.ps1` installs the NVIDIA GRID driver, NICE DCV, the Epic
Games Launcher and Visual Studio 2022 (C++ game and desktop workloads), then
reboots. Visual Studio makes this take 30 to 60 minutes. Progress:
`C:\setup\setup.log`.

Then, by hand: sign in to the Epic Games Launcher and install UE 5.5.

## Connecting

```sh
# Administrator password (available a few minutes after launch)
aws ec2 get-password-data --instance-id <id> \
  --priv-launch-key ~/.ssh/unrealzzt-workstation.pem --query PasswordData --output text
# Public IP (changes on every stop/start)
aws ec2 describe-instances --instance-ids <id> \
  --query 'Reservations[0].Instances[0].PublicIpAddress' --output text
```

Open `https://<ip>:8443` in a browser, or the DCV client, and sign in as
`Administrator`. The certificate is self-signed.

If your IP changes, replace the security group's rules with the new `/32`.

## Cost

About $1.60/hour while running (on-demand, Windows included). Stopped: only
the 300 GB gp3 volume, about $24/month. Stop it when not in use:

```sh
aws ec2 stop-instances --instance-ids <id>
aws ec2 start-instances --instance-ids <id>
```
