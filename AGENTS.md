# HVM development

- Write documentation, code comments, and commit messages in English.
- Target C++20, MSVC, Windows x64, and the public Direct3D 12 and DXGI APIs. Keep NVIDIA, AMD, and Intel discrete GPUs in scope.
- Query optional capabilities before using them. Report unsupported and unavailable queries separately.
- Keep guest offsets, CPU mappings, GPU virtual addresses, residency, and data ownership distinct. Document queue ordering, barriers, and fence ownership.
- Use original implementations. Cite external research and preserve applicable licenses for any dependencies.
- For GPU changes, record the SDK, OS, driver, adapter, commands, and validation status. Record platform limitations and report only checks that actually ran.
