ByteAddressBuffer Input : register(t0);
RWByteAddressBuffer Output : register(u0);

[numthreads(256, 1, 1)]
void main(uint3 group : SV_GroupID, uint lane : SV_GroupIndex)
{
    uint offset = ((group.y * 1024 + group.x) * 256 + lane) * 4;
    Output.Store(offset, Input.Load(offset));
}
