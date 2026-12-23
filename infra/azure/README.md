# Azure Windows GPU workstation

The same job as the AWS box, on the personal pay-as-you-go subscription
"Personal" (`00000000-0000-0000-0000-000000000000`, tenant "Default
Directory"). Every command passes `--subscription` explicitly; the CLI's
default subscription belongs to other work and is left alone.

## What it is

- `Standard_NV12ads_A10_v5` in East US: 12 vCPU, 110 GB RAM, a third of an
  NVIDIA A10 (8 GB), Windows Server 2022 Gen2.
- Spot by default: about $0.27/hour against $1.46 regular. Azure may evict
  it when it needs the capacity; it is deallocated, not deleted, and
  `vm.sh start` brings it back. `UNREALZZT_PRIORITY=Regular` launches a
  regular VM instead.
- 256 GB Standard SSD (about $19/month, kept while deallocated) and a
  Standard public IP (about $4/month).
- Network security group `unrealzzt-ws-nsg`, every rule from one IP: RDP
  3389, the Pixel Streaming web player on 80, the ZZT browser client on
  8080, and UDP for the stream's WebRTC media. `vm.sh start` moves the rules
  to the current IP.
- Nightly auto-shutdown at 19:00 UTC (02:00 in UTC+7).

## Budget

`unrealzzt-50`: $50 a month on the subscription, emailing the account and
the subscription owner at 50%, 80% and 100% of actual spend and at 100% of
forecast. It only warns; the nightly shutdown and Spot pricing are what keep
the bill down. At Spot prices $50 covers the disk and IP and about 100 hours
of running.

## Quota

New pay-as-you-go subscriptions start with 0 vCPUs for every GPU family. The
requests filed for East US: `lowPriorityCores` (Spot) 3 to 12,
`StandardNVADSA10v5Family` 0 to 12, regional `cores` 10 to 12.

## Use

```sh
infra/azure/launch-workstation.sh   # once quota allows: creates everything, starts first-boot setup
infra/azure/vm.sh status            # power state and setup progress
infra/azure/vm.sh info              # IP, RDP details, browser links
infra/azure/vm.sh stop              # deallocate when done; compute billing stops
infra/azure/vm.sh start             # start again (also after an eviction)
infra/azure/vm.sh delete            # remove everything, disk included
```

Connect with Microsoft's Windows App (RDP) on the Mac: the IP from
`vm.sh info`, user `zztadmin`, password in `~/.ssh/unrealzzt-azure-admin`.
Then sign in to the Epic Games Launcher and install UE 5.5.

`infra/remote.sh`, `remote-build.sh` and `remote-server.sh` work on this box
as on the AWS one (through `az vm run-command`); downloads come from
presigned links to the handoff bucket.

## Testing in the browser

- The ZZT browser client: `http://<ip>:8080`. The server here listens on
  `0.0.0.0:8080` (`C:\work\server-addr.txt`), so the Mac can play alongside
  the Unreal client.
- The Unreal game, by Pixel Streaming: `infra/remote-stream.sh start`, then
  open `http://<ip>`. Sign in over RDP once after each boot first: the game
  has to render in that desktop session. The first start installs Node.js
  for Epic's signalling server and builds its web player, which takes a few
  minutes.
