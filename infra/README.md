# Windows GPU workstation

One `g5.2xlarge` (8 vCPU, 32 GB RAM, NVIDIA A10G 24 GB) running Windows Server
2022 in `us-east-1`, for UE 5.5 editor work over NICE DCV and, later, Pixel
Streaming tests.

Account ids and the bucket name live in `infra/local.env`, which is not tracked:
copy `infra/local.env.example` and fill it in.

## Resources (all tagged `Project=unrealzzt`)

| Resource | Name / id |
|---|---|
| Key pair | `unrealzzt-workstation` (private key `~/.ssh/unrealzzt-workstation.pem`, used only to decrypt the Administrator password) |
| Security group | `UNREALZZT_SG`: DCV 8443 tcp/udp and RDP 3389 from one IP |
| IAM role + instance profile | `unrealzzt-workstation`: `s3:GetObject` on `dcv-license.us-east-1/*` (the DCV license check on EC2), read and write on the handoff bucket, and `AmazonSSMManagedInstanceCore` so the Mac can run commands on it |
| S3 bucket | `UNREALZZT_BUCKET`, private: `src/` holds the source zip and the server bundle, `out/` build and test logs (expire after 14 days) |
| Instance | `unrealzzt-workstation`, launched by `launch-workstation.sh` |

## First boot

`workstation-userdata.ps1` installs the NVIDIA GRID driver, NICE DCV, the Epic
Games Launcher, Visual Studio 2022 (C++ game and desktop workloads), Git with
Git LFS, Python with `websockets`, and the AWS CLI. It unpacks whatever
`push.sh` last put in the handoff bucket to `C:\work\unrealzzt` and
`C:\work\zzt-server`, registers the server as the `ZztServer` scheduled
task (started at every boot, as SYSTEM, log in `C:\work\zzt-server.log`),
then reboots. Visual Studio makes this take 30 to 60 minutes. Progress:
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

## Building from the Mac

Once UE 5.5 is installed, the edit-compile loop runs from the Mac through SSM
Run Command; DCV is only needed to look at the game.

```sh
infra/push.sh            # source (tracked files, edits included) + server bundle to S3
infra/remote-build.sh    # push, unpack on the box, build UnrealZZTEditor, run the UnrealZZT tests
infra/remote.sh 'Get-Content C:\work\build.log -Tail 50'   # any PowerShell
. infra/local.env; aws s3 cp s3://$UNREALZZT_BUCKET/out/build.log -   # the full log
```

The server, from the Mac:

```sh
infra/build-server-bundle.sh      # when zztmmo's unreal-protocol branch changes
infra/remote-server.sh update     # push the bundle and source, reinstall and restart the task
infra/remote-server.sh status     # task state, whether 8080 is listening, log tail
infra/remote-server.sh probe      # tools/probe_server.py on the box
infra/remote-server.sh stop|start
```

It listens on `127.0.0.1:8080` only, so nothing outside the box reaches it;
the browser client for a second player is at `http://127.0.0.1:8080` inside
the DCV session.

`remote-build.sh` unpacks over the previous tree, so `Intermediate` and
`Binaries` survive and builds stay incremental. A file deleted on the Mac
stays on the box until removed there. Untracked files are not pushed: add
them to git first.
