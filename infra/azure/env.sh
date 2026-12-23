# Shared settings for the Azure workstation. Every az call passes
# --subscription explicitly: the CLI's default subscription belongs to other
# work and is never changed or relied on here.
AZ_SUB=00000000-0000-0000-0000-000000000000   # "Personal", personal pay-as-you-go
AZ_RG=unrealzzt
AZ_LOC=eastus
AZ_VM=unrealzzt-ws
AZ_SIZE=${UNREALZZT_SIZE:-Standard_NV12ads_A10_v5}   # 12 vCPU, 110 GB, a third of an A10 (8 GB)
AZ_PRIORITY=${UNREALZZT_PRIORITY:-Spot}              # Spot (about $0.27/h) or Regular (about $1.46/h)
AZ_ADMIN=zztadmin
AZ_PASSWORD_FILE=$HOME/.ssh/unrealzzt-azure-admin
az_() { az "$@" --subscription "$AZ_SUB"; }
