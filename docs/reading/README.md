# Reading list

The papers, talks and articles behind the techniques in quat-3d, grouped by
area. Each entry says where the technique lives in the engine, so you can read
the source next to the paper.

**Status:** ✅ in the engine · 🔧 in an open PR · 🗺 planned on the [ROADMAP](../../ROADMAP.md)

For a broader survey of state-of-the-art techniques we have not adopted yet,
see the [real-time rendering tech radar](../research/reports/Real%20time%20rendering%20tech%20radar.md).

**Keeping it current:** when you implement a published technique, cite it in a
comment at the implementation and add it here in the same PR.

---

## Where to start

If you read only a few things, read these. They underpin most of the engine.

1. **Real-Time Rendering, 4th ed.** — Akenine-Möller, Haines, Hoffman et al.,
   2018. The reference text; chapters 9 (PBR), 11 (global illumination),
   12 (post) and 14 (volumetrics) map directly onto our renderer.
   [realtimerendering.com](https://www.realtimerendering.com/)
2. **Real Shading in Unreal Engine 4** — Karis, SIGGRAPH 2013 shading course.
   The BRDF and image-based-lighting model most engines (including ours) use.
   [notes (PDF)](https://blog.selfshadow.com/publications/s2013-shading-course/karis/s2013_pbs_epic_notes_v2.pdf)
3. **Moving Frostbite to Physically Based Rendering 3.0** — Lagarde & de Rousiers,
   SIGGRAPH 2014. The most complete practical PBR write-up: units, lights,
   materials, IBL. [course notes (PDF)](https://seblagarde.files.wordpress.com/2015/07/course_notes_moving_frostbite_to_pbr_v32.pdf)
   Its camera chapter (EV100 from aperture, shutter and ISO) is R20's
   physical exposure: `src/renderer/physical_camera.cpp`; R22.2.1 adds its
   pre-exposure and a photometric calibration so auto exposure spans a
   10⁻⁴ lux night to a 10⁵ lux noon (`include/engine/renderer/photometry.hpp`).
   Its light-units section (4.1: lumens, candela, nits, I = Φ / 4π for a
   point light) is how point lights (`point_light.lumens`) and emitters
   (`emissive_nits`) are authored since #166, with Unreal Engine's
   unit-aware light intensities as the model.
   [Unreal: physical lighting units](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-physical-lighting-units-in-unreal-engine)
4. **Physically Based Rendering: From Theory to Implementation, 4th ed.** —
   Pharr, Jakob, Humphreys. Free online; the theory behind microfacets,
   sampling and volumes. [pbr-book.org](https://pbr-book.org/4ed/contents)
5. **Advances in Real-Time Rendering** course archive (SIGGRAPH, 2006–today).
   Where studios publish what they ship. [advances.realtimerendering.com](https://advances.realtimerendering.com/)
   — and Stephen Hill's archive of the PBR shading courses:
   [blog.selfshadow.com/publications](https://blog.selfshadow.com/publications/)

---

## Engine architecture

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **FrameGraph: Extensible Rendering Architecture in Frostbite** — O'Donnell, GDC 2017. [GDC Vault](https://www.gdcvault.com/play/1024612/FrameGraph-Extensible-Rendering-Architecture-in) | Render graph: `src/rhi/render_graph.cpp`, `include/engine/rhi/render_graph.hpp` |
| ✅ | **ECS back and forth** (series) — Caini (author of entt), 2019. [part 1](https://skypjack.github.io/2019-02-14-ecs-baf-part-1/) | ECS on entt: `src/scene/` |
| 🔧 | **GPU-Driven Rendering Pipelines** — Haar & Aaltonen, SIGGRAPH 2015. [PDF](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf) | Per-view GPU instance culling with compacted visible lists and indirect draws (R6 / R9.4): `assets/shaders/instance_cull.slang`, `src/renderer/instance_cull_pass.cpp`; two-pass Hi-Z occlusion next. R5 GPU-driven rendering |
| 🔧 | **Shadow Caster Culling for Efficient Shadow Mapping** — Bittner, Mattausch, Silvennoinen & Wimmer, I3D 2011. [paper](https://www.cg.tuwien.ac.at/research/publications/2011/bittner-2011-scc/) | Per-cascade receiver-slice caster culling (the receiver-volume form, without the visibility mask): `src/renderer/instance_cull.cpp`, `assets/shaders/instance_cull.slang` |
| 🔧 | **Pixel Masks for Screen-Door Transparency** — Mulder, Groen & van Wijk, IEEE Visualization 1998. [DOI](https://doi.org/10.1109/VISUAL.1998.745294) | Complementary screen-door masks for the dithered LOD crossfade (R9.4.2): the incoming level keeps the pixels whose noise is below its share, the outgoing one the rest — `src/renderer/instance_lod.cpp`, `lib/gbuffer_common.slang` `LodDithered`; the `shadow_distance` fade-out of shadow casters (`shadow.slang` / `shadow_material.slang` `*_dithered`) |
| 🔧 | **Fast Extraction of Viewing Frustum Planes from the World-View-Projection Matrix** — Gribb & Hartmann, 2001. [PDF](https://www.gamedevs.org/uploads/fast-extraction-viewing-frustum-planes-from-world-view-projection-matrix.pdf) | Camera and shadow-cascade cull planes: `src/renderer/instance_cull.cpp`, `assets/shaders/instance_cull.slang`; fog volume culling (`select_fog_volumes`, `src/renderer/fog_pass.cpp`) |
| 🗺 | **Nanite: A Deep Dive** — Karis, Stubbe, Wihlidal, SIGGRAPH 2021. [PDF](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf) | R19 virtual geometry |

## Vulkan & GPU architecture

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **A trip through the Graphics Pipeline 2011** — Giesen. A 13-part tour of what the GPU and driver actually do with your draw calls. [index](https://fgiesen.wordpress.com/2011/07/09/a-trip-through-the-graphics-pipeline-2011-index/) | Background for all of `src/rhi/` and `src/renderer/` |
| ✅ | **Life of a triangle — NVIDIA's logical pipeline** — Christoph Kubisch (NVIDIA), 2015. [article](https://developer.nvidia.com/content/life-triangle-nvidias-logical-pipeline) | Background (warps, SMs, raster) |
| ✅ | **From Shader Code to a Teraflop: How GPU Shader Cores Work** — Fatahalian, SIGGRAPH *Beyond Programmable Shading* course (2009 and 2010 editions). SIMD lanes, latency hiding, why divergence costs. [SIGGRAPH 2010 slides (PDF)](http://bps10.idav.ucdavis.edu/talks/03-fatahalian_gpuArchTeraflop_BPS_SIGGRAPH2010.pdf) | Every compute pass |
| ✅ | **Occupancy explained** — Guthmann (AMD GPUOpen). Registers, LDS and waves in flight. [gpuopen.com](https://gpuopen.com/learn/occupancy-explained/) | Compute passes (particles, grass, terrain, GTAO) |
| ✅ | **Vulkan Guide** (Khronos) and **Synchronization Examples**. [docs.vulkan.org/guide](https://docs.vulkan.org/guide/latest/index.html) · [sync examples](https://github.com/KhronosGroup/Vulkan-Docs/wiki/Synchronization-Examples) | `src/rhi/` (sync2, dynamic rendering, descriptor buffer) |
| ✅ | **Yet another blog explaining Vulkan synchronization** — Themaister (Arntzen), 2019. [blog](https://themaister.net/blog/2019/08/14/yet-another-blog-explaining-vulkan-synchronization/) | Render-graph barrier insertion, `src/rhi/render_graph.cpp` |
| ✅ | **Breaking Down Barriers** (series) — Pettineo (MJP), 2018. What a GPU barrier really does in hardware. [part 1](https://therealmjp.github.io/posts/breaking-down-barriers-part-1-whats-a-barrier/) | same |
| ✅ | **Writing an efficient Vulkan renderer** — Kapoulkine, 2020 (blog edition of his *GPU Zen 2* chapter, 2019). Memory, descriptors, pipelines, command submission, sync. [zeux.io](https://zeux.io/2020/02/27/writing-an-efficient-vulkan-renderer/) | `src/rhi/` design |
| 🔧 | **Robust pipeline cache serialization** — Kapoulkine, 2023. Why a `VkPipelineCache` blob must be checked before the driver sees it (drivers may crash on a damaged one), and a prefix header with size, hash, device, driver version and pointer size to do it. [zeux.io](https://zeux.io/2023/03/30/robust-pipeline-cache-serialization/) | The on-disk pipeline cache's envelope (#76): `src/rhi/pipeline_cache_envelope.cpp`, `include/engine/rhi/pipeline_cache_store.hpp` |
| 🔧 | **xxHash specification (XXH64)** — Collet, *xxHash fast digest algorithm* v0.1.1. [spec](https://github.com/Cyan4973/xxHash/blob/dev/doc/xxhash_spec.md) | `engine::core::xxhash64` (`src/core/xxhash64.cpp`): the pipeline cache file's payload hash |
| 🔧 | **Ensuring data reaches disk** — Jeff Moyer, LWN, 2011. Write, fsync the file, rename, fsync the directory. [lwn.net](https://lwn.net/Articles/457667/) | `engine::core::write_file_durably` (`src/core/durable_file.cpp`): crash-safe pipeline cache saves |
| ✅ | **Vulkan Memory Allocator documentation** — AMD GPUOpen. [docs](https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/) | `src/rhi/gpu_allocator.cpp`, `vma_impl.cpp` |
| ✅ | **VK_EXT_descriptor_buffer** — Khronos Vulkan blog, November 2022. [vulkan.org](https://vulkan.org/blog/vk_ext_descriptor_buffer) · [extension proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_descriptor_buffer.html) | `src/rhi/descriptor_buffer.cpp` |

## Low-level CPU performance & concurrency

| | Reading | In quat-3d |
|---|---|---|
| 🗺 | **What Every Programmer Should Know About Memory** — Drepper, 2007. [PDF](https://www.akkadia.org/drepper/cpumemory.pdf) | R4.5 data-oriented CPU pass, added to the ROADMAP by #82 (caches, alignment, false sharing) |
| 🗺 | **Data-Oriented Design and C++** — Acton, CppCon 2014. [video](https://www.youtube.com/watch?v=rX0ItVEVjHc) | R4.5 data-oriented CPU pass |
| 🗺 | **Data-Oriented Design** (book) — Fabian. Free online. [dataorienteddesign.com](https://www.dataorienteddesign.com/dodbook/) | R4.5 |
| 🗺 | **Gallery of Processor Cache Effects** — Ostrovsky, 2010. Seven tiny experiments that make cache behaviour visible. [blog](https://igoro.com/archive/gallery-of-processor-cache-effects/) | R4.5 |
| 🗺 | **Software optimization resources** — Fog. Instruction tables, microarchitecture guide, C++ optimisation manual. [agner.org/optimize](https://www.agner.org/optimize/) | R4.5 (SIMD, branch costs) |
| ✅ | **An Introduction to Lock-Free Programming** and the memory-ordering series — Preshing, 2012. [preshing.com](https://preshing.com/20120612/an-introduction-to-lock-free-programming/) | Acquire/release atomics: asset load state (`include/engine/asset/asset_manager.hpp`), shader hot-reload worker hand-off (`src/rhi/shader_hot_reload.cpp`) |
| 🗺 | **Parallelizing the Naughty Dog Engine Using Fibers** — Gyrling (Naughty Dog), GDC 2015. [GDC Vault](https://www.gdcvault.com/play/1022186/Parallelizing-the-Naughty-Dog-Engine) | An engine job system (not on the ROADMAP yet; today Jolt runs its own `JobSystemThreadPool` in `src/physics/physics_world.cpp`, and R1 plans thread-pool asset loads) |
| 🗺 | **Job System 2.0: Lock-Free Work Stealing** (series) — Reinalter (Molecular Matters), 2015. [part 1](https://blog.molecular-matters.com/2015/08/24/job-system-2-0-lock-free-work-stealing-part-1-basics/) | Engine job system (as above) |

## Instrumentation, profiling & GPU debugging

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Tracy profiler manual** — Taudul. [manual (PDF)](https://github.com/wolfpld/tracy/releases/latest/download/tracy.pdf) · [github.com/wolfpld/tracy](https://github.com/wolfpld/tracy) | R4 profiling: CPU/GPU zones, `profile.*` remote + MCP tools (#82) |
| 🔧 | **Timestamp queries** — Vulkan specification, *Queries → Timestamp Queries*. [docs.vulkan.org](https://docs.vulkan.org/spec/latest/chapters/queries.html#queries-timestamps) | R4 per-pass GPU timing via `vkCmdWriteTimestamp2` (#82) |
| ✅ | **RenderDoc documentation** — Karlsson. Frame capture and GPU debugging. [renderdoc.org/docs](https://renderdoc.org/docs/) | Debugging any pass (external tool; no in-engine capture hooks) |
| ✅ | **Flame Graphs** — Gregg. Reading CPU profiles (and his *Systems Performance* book for the full method). [brendangregg.com](https://www.brendangregg.com/flamegraphs.html) | Reading CPU sampling profiles of the engine (e.g. Linux `perf`; not wired into the build) |
| ✅ | **Validation layers guide** — Khronos Vulkan Guide. [docs.vulkan.org](https://docs.vulkan.org/guide/latest/validation_overview.html) | Debug builds enable the validation layer (`src/app/application.cpp`); `engine_tests --validation` or `QUAT_VALIDATION=1` runs the GPU tests under it |
| 🔧 | **FLIP: A Difference Evaluator for Alternating Images** — Andersson, Nilsson, Akenine-Möller, Oskarsson, Åström & Fairchild, HPG 2020 (Proc. ACM Comput. Graph. Interact. Tech. 3(2)). [NVIDIA Research](https://research.nvidia.com/publication/2020-07_flip-difference-evaluator-alternating-images) · [reference code](https://github.com/NVlabs/flip) | S10 look targets: the perceptual budget of each CI capture against its blessed reference, with NVIDIA's `flip-evaluator` (`scripts/look_metrics.py`, `tests/looks/`) |
| 🔧 | **The CIEDE2000 Color-Difference Formula: Implementation Notes, Supplementary Test Data, and Mathematical Observations** — Sharma, Wu & Dalal, Color Research & Application 30(1), 2005. [PDF](https://hajim.rochester.edu/ece/sites/gsharma/ciede2000/ciede2000noteCRNA.pdf) | S10 look targets: a region's mean colour within ΔE₀₀ of its target (scikit-image's implementation, checked against the paper's test pairs in `tests/scripts/look_targets_test.py`) |

## Materials & shading (PBR)

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Microfacet Models for Refraction through Rough Surfaces** — Walter et al., EGSR 2007 (the GGX distribution). [PDF](https://www.cs.cornell.edu/~srm/publications/EGSR07-btdf.pdf) | `assets/shaders/lighting.slang`, `lib/pbr.slang`; its Blinn-Phong / Beckmann correspondence (α = √(2 / (n + 2))) converts FBX Phong shininess to roughness on import, `src/cook/fbx/fbx_materials.cpp` (#338) |
| ✅ | **Understanding the Masking-Shadowing Function in Microfacet-Based BRDFs** — Heitz, JCGT 2014 (height-correlated Smith). [JCGT](https://jcgt.org/published/0003/02/03/) | `lib/pbr.slang` |
| ✅ | **Physically-Based Shading at Disney** — Burley, SIGGRAPH 2012. [PDF](https://media.disneyanimation.com/uploads/production/publication_asset/48/asset/s2012_pbs_disney_brdf_notes_v3.pdf) | Material parameterisation |
| ✅ | **Real Shading in Unreal Engine 4** — Karis 2013 (see *Where to start*) | Split-sum IBL, `lib/pbr.slang` |
| ✅ | **Filtering Distributions of Normals for Shading Antialiasing** — Kaplanyan, Hill, Patney, Lefohn, HPG 2016; refined by Tokuyoshi & Kaplanyan, I3D 2019. [NVIDIA Research](https://research.nvidia.com/publication/2016-06_filtering-distributions-normals-shading-antialiasing) | Geometric specular AA, `lib/pbr.slang` |
| ✅ | **Revisiting Physically Based Shading at Imageworks** — Kulla & Conty, SIGGRAPH 2017 (energy-conserving multiple scattering). [course page](https://blog.selfshadow.com/publications/s2017-shading-course/) | Punctual-light compensation (Filament's form): `assets/shaders/lib/brdf_energy.slang`, `lighting.slang` |
| ✅ | **A Multiple-Scattering Microfacet Model for Real-Time Image-based Lighting** — Fdez-Agüera, JCGT 2019. [JCGT](https://jcgt.org/published/0008/01/03/) | `lib/brdf_energy.slang` (`ibl_energy`), `lighting.slang`; the DFG LUT it reads, `ibl_brdf_lut.slang` |
| ✅ | **Horizon Occlusion for Normal Mapped Reflections** — Russell (Marmoset), 2014, as used in Jimenez et al., *Practical Realtime Strategies for Accurate Indirect Occlusion*, SIGGRAPH 2016. [Marmoset](https://marmosetco.tumblr.com/post/81245981087) | `lib/brdf_energy.slang` (`horizon_occlusion`), geometric normal from depth in `lighting.slang` |
| ✅ | **Real-time Shading with Filtered Importance Sampling** — Křivánek & Colbert, GPU Gems 3 ch. 20, 2008. [NVIDIA](https://developer.nvidia.com/gpugems/gpugems3/part-iii-rendering/chapter-20-gpu-based-importance-sampling) | HDRI GGX prefilter: `assets/shaders/env_prefilter.slang` (R21) |
| ✅ | **An Efficient Representation for Irradiance Environment Maps** — Ramamoorthi & Hanrahan, SIGGRAPH 2001. [PDF](https://cseweb.ucsd.edu/~ravir/papers/envmap/envmap.pdf) | SH9 irradiance: `assets/shaders/lib/sh9.slang`, `sh_project.slang`, `sh_irradiance.slang` (R21) |

## Lighting pipeline

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Clustered Deferred and Forward Shading** — Olsson, Billeter, Assarsson, HPG 2012. [preprint (PDF)](https://www.cse.chalmers.se/~uffe/clustered_shading_preprint.pdf) | `assets/shaders/light_cull.slang`, `lib/clustered_lights.slang`, `include/engine/renderer/light_clusters.hpp` |
| ✅ | **A Primer On Efficient Rendering Algorithms & Clustered Shading** — Ortiz, 2018. Approachable walkthrough. [blog](https://www.aortiz.me/2018/12/21/CG.html) | same |
| 🔧 | **Dynamic Diffuse Global Illumination with Ray-Traced Irradiance Fields** (DDGI) — Majercik, Guertin, Nowrouzezahrai, McGuire, JCGT 2019. [JCGT](https://jcgt.org/published/0008/02/01/) | R15.1 radiance cache: octahedral irradiance + distance-moment atlases, Chebyshev visibility, hysteresis, infinite bounce — `lib/probe_volume.slang`, `gi_probe_blend.slang`, `include/engine/renderer/probe_grid.hpp` |
| 🔧 | **Scaling Probe-Based Real-Time Dynamic Global Illumination for Production** — Majercik, Marrs, Spjut, McGuire, JCGT 2021. [JCGT](https://jcgt.org/published/0010/02/01/) | Probe relocation and classification, scrolling volumes, back-face distances — `gi_probe_relocate.slang`, `probe_grid.hpp` |
| 🔧 | **Getting More Physical in Call of Duty: Black Ops II** — Lazarov, SIGGRAPH 2013 Physically Based Shading course. [course page](https://blog.selfshadow.com/publications/s2013-shading-course/) | Environment-map normalisation: the sky's specular scaled by the radiance cache's irradiance over the IBL's, so rooms do not reflect an unoccluded sky — `lighting.slang` `gi_sample` (R15.1) |
| 🔧 | **Variance Shadow Maps** — Donnelly, Lauritzen, I3D 2006. [paper](https://www.punkuser.net/vsm/vsm_paper.pdf) | Chebyshev visibility from distance moments with a minimum variance: the radiance cache's probe visibility floors the variance with the tracer's hit-distance error — `lib/probe_volume.slang` (R15.1) |
| 🔧 | **A Fast Voxel Traversal Algorithm for Ray Tracing** — Amanatides & Woo, Eurographics 1987. [PDF](http://www.cse.yorku.ca/~amana/research/grid.pdf) | Tier-0 GI tracer's 3D-DDA, `lib/gi_voxels.slang` |
| 🔧 | **Fast Parallel Surface and Solid Voxelization on GPUs** — Schwarz & Seidel, SIGGRAPH Asia 2010. [ACM](https://dl.acm.org/doi/10.1145/1882261.1866201) | Conservative triangle / box overlap of the GI voxeliser, `gi_voxelize.slang` |
| 🔧 | **Octree-Based Sparse Voxelization Using the GPU Hardware Rasterizer** — Crassin & Green, OpenGL Insights 2012. [PDF](https://www.seas.upenn.edu/~pcozzi/OpenGLInsights/OpenGLInsights-SparseVoxelization.pdf) | Order-independent voxel averages with integer atomics, `lib/gi_voxels.slang` |
| 🔧 | **A Survey of Efficient Representations for Independent Unit Vectors** — Cigolle et al., JCGT 2014. [JCGT](https://jcgt.org/published/0003/02/01/) | Octahedral probe encoding, `probe_grid.hpp` / `lib/probe_volume.slang` |
| 🗺 | **ReSTIR GI: Path Resampling for Real-Time Path Tracing** — Ouyang et al., HPG 2021. [NVIDIA Research](https://research.nvidia.com/publication/2021-06_restir-gi-path-resampling-real-time-path-tracing) | GI track |
| 🗺 | **Lumen: Real-time Global Illumination in Unreal Engine 5** — Wright et al., SIGGRAPH 2022. [PDF](https://advances.realtimerendering.com/s2022/SIGGRAPH2022-Advances-Lumen-Wright%20et%20al.pdf) | GI track |

## Shadows & ambient occlusion

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Parallel-Split Shadow Maps on Programmable GPUs** — Zhang, Sun, Nyman, GPU Gems 3 ch. 10 (2007). [online](https://developer.nvidia.com/gpugems/gpugems3/part-ii-light-and-shadows/chapter-10-parallel-split-shadow-maps-programmable-gpus) | Cascade splits, `include/engine/renderer/csm.hpp` |
| ✅ | **Sample Distribution Shadow Maps** — Lauritzen, Salvi, Lefohn, I3D 2011 / SIGGRAPH 2010 course. [slides (PDF)](https://www.advances.realtimerendering.com/s2010/Lauritzen-SDSM(SIGGRAPH%202010%20Advanced%20RealTime%20Rendering%20Course).pdf) | Depth-bounds-fitted cascades, `csm.hpp` |
| ✅ | **Stable Cascaded Shadow Maps** — Valient, ShaderX6 (2008); also Microsoft's **Cascaded Shadow Maps** article. [learn.microsoft.com](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/cascaded-shadow-maps) | Texel snapping, `csm.hpp` |
| 🔧 | **Moving Frostbite to Physically Based Rendering 3.0** — Lagarde & de Rousiers, SIGGRAPH 2014 course notes, section 4.10.2: specular occlusion from the ambient visibility and NdotV. [PDF](https://seblagarde.files.wordpress.com/2015/07/course_notes_moving_frostbite_to_pbr_v32.pdf) | `specular_occlusion_from_visibility` in `lib/occlusion.slang`: still water's specular occlusion in `lighting.slang`, where the GTAO cone test steps for a near-mirror lobe (R14.1) |
| ✅ | **Practical Realtime Strategies for Accurate Indirect Occlusion** (GTAO) — Jimenez, Wu, Pesce, Jarabo, SIGGRAPH 2016. [PDF](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf) | `assets/shaders/gtao.slang`, `lib/occlusion.slang` (multi-bounce, eq. 10) |
| ✅ | **XeGTAO** — Strugar & McCalla (Intel), MIT-licensed reference implementation we port. [GitHub](https://github.com/GameTechDev/XeGTAO) | `gtao.slang`, `gtao_denoise.slang` |
| ✅ | **Accurate Normal Reconstruction from Depth Buffer** — Yuwen Wu, 2021. [blog](https://atyuwen.github.io/posts/normal-reconstruction) | `lib/occlusion.slang` contact shadows: `depth_slope` picks each axis's neighbour on the texel's own surface by second difference (#86) |
| 🔧 | **Hashed Alpha Testing** — Wyman & McGuire, I3D 2017. [NVIDIA Research](https://research.nvidia.com/labs/rtr/publication/wyman2017hashed) | Alpha MASK cut-outs (#70). R25.2's leaf drop thins whole leaf-cluster cells by a hash against the season's density instead (`lib/seasonal.slang`): stable leaves, not per-pixel noise |
| 🔧 | **Anti-aliased Alpha Test: The Esoteric Alpha To Coverage** — Golus, 2017 (coverage-preserving mips). [Medium](https://bgolus.medium.com/anti-aliased-alpha-test-the-esoteric-alpha-to-coverage-8b177335ae4f) | #70 |

## Sky, atmosphere, clouds & fog

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **A Scalable and Production Ready Sky and Atmosphere Rendering Technique** — Hillaire, EGSR 2020. [publications page](https://sebh.github.io/publications/) · [reference code](https://github.com/sebh/UnrealEngineSkyAtmosphere) | `lib/atmosphere.slang`, `atmos_multiscatter.slang`, `atmos_skyview.slang`; 🔧 its aerial perspective volume (sec. 5.3): `lib/aerial_perspective.slang`, `atmos_aerial.slang` (R13.3); from the camera's altitude with per-sample light zenith, the medium as settings, the height fog in the same march, applied to transparents and particles (`lib/media.slang`, R27.4) |
| ✅ | **Precomputed Atmospheric Scattering** — Bruneton & Neyret, EGSR 2008. [HAL](https://hal.archives-ouvertes.fr/inria-00288758) | Transmittance LUT parameterisation, `lib/atmosphere.slang` |
| 🔧 | **The Real-time Volumetric Cloudscapes of Horizon: Zero Dawn** — Schneider & Vos, SIGGRAPH 2015; and **Real-Time Volumetric Cloudscapes**, Schneider, GPU Pro 7 (2016). [Guerrilla](https://www.guerrilla-games.com/read/the-real-time-volumetric-cloudscapes-of-horizon-zero-dawn) | R13.4 clouds v2: Perlin-Worley / Worley noise (`lib/cloud_noise.slang`), GPU Pro 7's per-type height gradients (stratus / stratocumulus / cumulus, deepened by rain: `cloud_type_gradient`, `cloud_height_profile`, R13.4.11), coverage remap, adaptive stepping, quarter resolution + reprojection (`lib/clouds.slang`, `cloud_march.slang`, `cloud_temporal.slang`); the in-scatter probability whose dark bases the ambient's column transmittance reproduces physically (`cloud_ambient`) |
| 🔧 | **Nubis: Authoring Real-Time Volumetric Cloudscapes with the Decima Engine** — Schneider, SIGGRAPH 2017. [Guerrilla](https://www.guerrilla-games.com/read/nubis-authoring-real-time-volumetric-cloudscapes-with-the-decima-engine) | Weather-driven coverage / type / precipitation (`cloud_weather` in `lib/clouds.slang`); detail erosion faded with distance, done here by the footprint-filtered detail (`cloud_detail_lod`); the in-scatter probability's depth term (`cloud_in_scatter_probability`, R13.4.11: on the multiple-scattering (two-stream) term only; the vertical term is the ambient's column transmittance here) |
| ✅ | **The Unreasonable Effectiveness of Quasirandom Sequences** — Roberts, 2018 (the R1 / golden-ratio additive recurrence). [extremelearning.com.au](https://extremelearning.com.au/unreasonable-effectiveness-of-quasirandom-sequences/) | `cloud_march.slang`: each texel's march jitter advances along it per frame from a spatially white seed (#145; `tests/render/volumetric_clouds_jitter_test.cpp`) |
| 🗺 | **Nubis, Evolved** (2022) and **Nubis³: Methods (and madness) to model and render immersive real-time voxel-based clouds** (2023) — Schneider. [Nubis Evolved](https://www.guerrilla-games.com/read/nubis-evolved) · [Nubis³](https://www.guerrilla-games.com/read/nubis-cubed) | Voxel cloud authoring (not adopted: R13.4 keeps the procedural 2.5D layer) |
| 🔧 | **Physically Based Sky, Atmosphere and Cloud Rendering in Frostbite** — Hillaire, SIGGRAPH 2016. [PDF](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/s2016_pbs_frostbite_sky_clouds.pdf) | R13.4 cloud lighting: dual-lobe phase, step integration, ambient from the sky above and the ground below (`cloud_ambient`, `cloud_ground_radiance` in `lib/clouds.slang`) |
| 🔧 | **Oz: The Great and Volumetric** — Wrenninge, Kulla & Lundqvist, SIGGRAPH 2013 talk. [ACM](https://dl.acm.org/doi/10.1145/2504459.2504518) | Multiple-scattering octaves: since #341 only the cloud shadow map's softened transmittance (`cloud_octave_transmittance`, `lib/clouds.slang`) |
| 🔧 | **Radiative Transfer Revisited: Two-Stream Models** — G. L. Stephens, AT622 lecture notes, sec. 15 (Colorado State University). [PDF](https://reef.atmos.colostate.edu/~odell/AT622/stephens_notes/AT622_section15.pdf) | Clouds' multiple scattering (#341): a non-absorbing slab's two-stream transmittance T = 1 / (1 + γ τ) in the form of eq. 15.20b (whose hemispheric closure has γ = (1 − g) / 2; we use the Eddington γ1, Toon et al. 1989, Table 1) and the two streams inside it (Example 15.3), g = 0.85 for water droplets; the sun's diffuse light and the ambient through the column (`cloud_two_stream_transmittance`, `cloud_light_scattering`, `cloud_ambient_transmittance` in `lib/clouds.slang`) |
| 🔧 | **Two-Stream Approximations to Radiative Transfer in Planetary Atmospheres: A Unified Description of Existing Methods and a New Improvement** — Meador & Weaver, J. Atmos. Sci. 37, 1980. [DOI](https://doi.org/10.1175/1520-0469(1980)037%3C0630:TSATRT%3E2.0.CO;2); **Rapid calculation of radiative heating rates and photodissociation rates in inhomogeneous multiple scattering atmospheres** — Toon, McKay, Ackerman & Santhanam, JGR 94, 1989, Table 1. [DOI](https://doi.org/10.1029/JD094iD13p16287) | The clouds' two-stream γ (#316): the Eddington closure's γ1 = γ2 = (7 − ω(4 + 3g)) / 4 at ω = 1, i.e. 3(1 − g)/4, whose thick-slab transmittance follows the diffusion limit (`CLOUD_TWO_STREAM_GAMMA` in `lib/clouds.slang`, `k_cloud_two_stream_gamma`) |
| 🔧 | **Hash Functions for GPU Rendering** — Jarzynski & Olano, JCGT 2020. [JCGT](https://jcgt.org/published/0009/03/02/) | `pcg3d` lattice hash of the cloud noise (bit-identical on the CPU) |
| 🔧 | **A Cellular Texture Basis Function** — Worley, SIGGRAPH 1996; **Improving Noise** — Perlin, SIGGRAPH 2002. | `lib/cloud_noise.slang` |
| 🔧 | **Curl-Noise for Procedural Fluid Flow** — Bridson, Hourihan & Nordenstam, SIGGRAPH 2007. [PDF](https://www.cs.ubc.ca/~rbridson/docs/bridson-siggraph2007-curlnoise.pdf) | Detail distortion (`cloud_curl_noise`) |
| 🔧 | **Volumetric Fog: Unified Compute Shader-Based Solution to Atmospheric Scattering** — Wronski, SIGGRAPH 2014. [PDF](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf) | R13.3 froxel fog: `lib/fog.slang`, `fog_scatter.slang`, `fog_integrate.slang` |
| 🔧 | **Physically Based and Unified Volumetric Rendering in Frostbite** — Hillaire, SIGGRAPH 2015. [EA](https://www.ea.com/news/physically-based-unified-volumetric-rendering-in-frostbite) | R13.3 froxel fog (energy-conserving integration, temporal jitter), and the clouds' step integration (`integrate_step`) |
| 🔧 | **Radiative Transfer** — Chandrasekhar, 1960 (Dover). | Single scattering transmitted through the thin cirrus slab (`cirrus_transmitted`, `lib/cirrus.slang`) |
| 🔧 | **Heat Transfer by Infrared Radiation in the Atmosphere** — Elsasser, Harvard Meteorological Studies 6, 1942: the diffusivity factor 1.66 (see Liou, *An Introduction to Atmospheric Radiation*, 2002, sec. 4.2). | Diffuse light through the cloud column: `cloud_ambient_transmittance`, `lib/clouds.slang` |
| 🔧 | **Joint Bilateral Upsampling** — Kopf, Cohen, Lischinski & Uyttendaele, SIGGRAPH 2007. [ACM](https://dl.acm.org/doi/10.1145/1276377.1276497) | Depth-aware upsample of the quarter-resolution clouds (`lib/cloud_upsample.slang`, `atmospherics_composite.slang`; #157) |
| 🔧 | **High-Speed, Off-Screen Particles** — Cantlay, GPU Gems 3 ch. 23, 2007. [NVIDIA](https://developer.nvidia.com/gpugems/gpugems3/part-iv-image-effects/chapter-23-high-speed-screen-particles) | The edge problem of compositing a low-resolution pass over full-resolution geometry; the clouds' nearest-class fallback (`atmospherics_composite.slang`) |
| 🔧 | **Pyramidal Parametrics** — Williams, SIGGRAPH 1983. [ACM](https://dl.acm.org/doi/10.1145/964967.801126) | The cloud detail volume's box-filtered mip chain (`cloud_noise_mip.slang`) sampled at its footprint's level (`cloud_detail_lod`, `lib/clouds.slang`) |

## Astronomy & time of day

The world clock and ephemerides of R22.1 (`src/astro/`, `src/scene/world_clock.cpp`) and the night sky of R22.2 (slice 1: exposure, ground, bright stars).

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Astronomical Algorithms, 2nd ed.** — Meeus, Willmann-Bell, 1998 (ISBN 978-0-943396-61-3). Julian day (ch. 7), sidereal time (12), coordinate transforms (13), refraction (16), precession (21), nutation (22), the low-accuracy Sun and the equation of time (25, 28), the Moon's position (47), phase and bright limb (48), libration (53); its worked examples are our test cases | `src/astro/`, `tests/astro/` (#87) |
| 🔧 | **The lunar ephemeris ELP 2000** — Chapront-Touzé & Chapront, A&A 124, 50, 1983 (ELP-2000/82, the theory behind Meeus' tables 47.A/47.B). [ADS](https://ui.adsabs.harvard.edu/abs/1983A%26A...124...50C/abstract) | `src/astro/moon_terms.cpp`, `src/astro/moon.cpp` (#87) |
| 🔧 | **Astronomical refraction** — Sæmundsson, Sky & Telescope, July 1986, p. 70. The refraction-from-true-altitude formula (Meeus 16.4) | `refraction()`, `src/astro/coords.cpp` (#87) |
| 🔧 | **Text-Book on Spherical Astronomy** — W. M. Smart, Cambridge University Press (the 1956 edition Meeus cites for 28.3). The equation of time from L0, M, e and ε | `equation_of_time_min`, `src/astro/sun.cpp` (#87) |
| 🔧 | **NOAA Solar Calculator** — NOAA Global Monitoring Laboratory; the same low-accuracy solar algorithm (after Meeus). [calculator](https://gml.noaa.gov/grad/solcalc/) · [calculation details](https://gml.noaa.gov/grad/solcalc/calcdetails.html) | `src/astro/sun.cpp` (#87) |
| 🔧 | **Astronomy on the Personal Computer, 4th ed.** — Montenbruck & Pfleger, Springer, 2000. Rise / set / twilight by scanning the altitude, interpolating each step and refining crossings and grazing extrema | `src/astro/events.cpp` (#87) |
| 🔧 | **Five Millennium Canon of Solar Eclipses** (ΔT polynomials) — Espenak & Meeus, NASA/TP-2006-214141. [ΔT expressions](https://eclipse.gsfc.nasa.gov/SEcat5/deltatpoly.html) | `delta_t_seconds`, `src/astro/time.cpp` (#87) |
| 🔧 | **chrono-Compatible Low-Level Date Algorithms** — Hinnant. [article](https://howardhinnant.github.io/date_algorithms.html) | `days_from_civil` / `civil_from_days` (#87) |
| 🔧 | **A model of the brightness of moonlight** — Krisciunas & Schaefer, PASP 103, 1033, 1991. [DOI](https://doi.org/10.1086/132921) | Moon illuminance, `src/astro/moon.cpp` (#87) |
| 🔧 | **Revised optical air mass tables and approximation formula** — Kasten & Young, Applied Optics 28(22), 4735, 1989. [DOI](https://doi.org/10.1364/AO.28.004735) | `airmass`, `src/astro/coords.cpp` (#87) |
| 🔧 | **Reference luminous solar constant and solar luminance for illuminance calculations** — Darula, Kittler & Gueymard, Solar Energy 79(5), 559, 2005. [DOI](https://doi.org/10.1016/j.solener.2005.01.004) | Sun illuminance (133 334 lx), `src/astro/sun.cpp` (#87) |
| 🔧 | **A Physically-Based Night Sky Model** — Jensen, Durand, Stark, Premože, Dorsey & Shirley, SIGGRAPH 2001. The canonical reference for R22.2: stars, moonlight, airglow, zodiacal light, scotopic viewing | Star field as physical point sources and the ~10⁻³ lux night-sky floor (`star_field.slang`, `photometry.hpp`, R22.2.1); airglow, zodiacal light, scotopic viewing in later slices |
| 🔧 | **The Bright Star Catalogue, 5th revised ed.** — Hoffleit & Warren, Yale University Observatory, 1991 (CDS / NASA ADC catalogue V/50). [VizieR](https://cdsarc.cds.unistra.fr/viz-bin/cat/V/50) | `assets/sky/bright_stars.qsc`, `scripts/cook-star-catalogue.py` (R22.2.1) |
| 🔧 | **New insights into black bodies** — Ballesteros, EPL 97, 34008, 2012 (B−V → effective temperature). [DOI](https://doi.org/10.1209/0295-5075/97/34008) | `star_temperature_k`, `src/astro/star_catalogue.cpp` (R22.2.1) |
| 🔧 | **Simple Analytic Approximations to the CIE XYZ Color Matching Functions** — Wyman, Sloan & Shirley, JCGT 2(2), 2013. [paper](https://jcgt.org/published/0002/02/01/) | Star colours from black bodies, `blackbody_rgb` (R22.2.1) |
| 🔧 | **Telescopic limiting magnitudes** — Schaefer, PASP 102, 212, 1990 (and Allen's *Astrophysical Quantities*): the magnitude zero point, 2.54 µlux at V = 0. [DOI](https://doi.org/10.1086/132629) | `star_illuminance_lux` (R22.2.1) |
| 🔧 | **Scintillation of stars** — Young, AJ 72, 747, 1967; and **Atmospheric intensity scintillation of stars** — Dravins, Lindegren, Mezey & Young, PASP 109, 173, 1997. [DOI](https://doi.org/10.1086/133872) | Log-normal twinkling growing with airmass, `star_field.slang` (R22.2.1) |
| 🔧 | **Precomputed Atmospheric Scattering** — Bruneton & Neyret, EGSR 2008 (the ground irradiance texture). [paper](https://inria.hal.science/inria-00288758) | Sky irradiance LUT and the lit ground below the horizon, `atmos_sky_irradiance.slang`, `lib/atmosphere.slang` (R22.2.1, #98, #13) |
| 🗺 | **Model for artificial night-sky illumination** — Garstang, PASP 98, 1986 | R22.2 light-pollution skyglow |
| 🗺 | **Theory of Reflectance and Emittance Spectroscopy** — Hapke, Cambridge University Press (2nd ed. 2012). Lunar BRDF and the opposition surge | R22.2 Moon shading |
| 🗺 | **A Spatial Post-Processing Algorithm for Images of Night Scenes** — Thompson, Shirley & Ferwerda, Journal of Graphics Tools 7(1), 2002 | R22.2 night perception (blue shift, acuity loss, noise) |
| 🗺 | **Perceptually Based Tone Mapping for Low-Light Conditions** — Kirk & O'Brien, SIGGRAPH 2011 | R22.2 scotopic / mesopic tone mapping |

## Seasons & climate

The season state and climate of R25.1 (`src/scene/season.cpp`, `src/weather/climate*.cpp`). Seasonal materials (R25.2) and the snow masks planned for R25.3 are listed under their rendering topics.

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Temperature and pressure dependence of the rain-snow phase transition over land and ocean** — Dai, Geophysical Research Letters 35, L12802, 2008. [DOI](https://doi.org/10.1029/2008GL033295). The tanh fit of snow frequency against air temperature (land: 50 % near +1.2 °C) | `snow_fraction`, `src/weather/climate.cpp` (R25.1) |
| 🔧 | **A model for diurnal variation in soil and air temperature** — Parton & Logan, Agricultural Meteorology 23, 205, 1981. [DOI](https://doi.org/10.1016/0002-1571(81)90105-9). The diurnal course: a day sine from the minimum at sunrise + c to sunset (maximum at solar noon + c + a), an exponential night decay (a = 1.86 h, b = 2.2, c = −0.17 h for air at 150 cm), shaped by the day length; the night form normalised to end exactly at the minimum | `diurnal_course`, `src/weather/climate.cpp` (R25.1) |
| 🔧 | **What are the seasons?** — Trenberth, Bulletin of the AMS 64(11), 1276, 1983. [DOI](https://doi.org/10.1175/1520-0477(1983)064<1276:WATS>2.0.CO;2). Astronomical vs temperature seasons and the ~1-month lag of the annual cycle that shapes the default climate | `Climate` defaults, `include/engine/weather/climate.hpp` (R25.1) |
| 🔧 | **A class of local interpolating splines** — Catmull & Rom, in Computer Aided Geometric Design, Academic Press, 1974. The uniform spline through the climate keys (periodic) | `sample_curve`, `src/weather/climate.cpp` (R25.1) |
| 🔧 | **Fast splittable pseudorandom number generators** — Steele, Lea & Flood, OOPSLA 2014. [DOI](https://doi.org/10.1145/2660193.2660195). SplitMix64, a stateless hash per weather period | `weather_day`, `src/weather/climate_sequence.cpp` (R25.1) |

## Anti-aliasing, post-processing & camera

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Lightness Perception in Tone Reproduction for High Dynamic Range Images** — Krawczyk, Myszkowski & Seidel, Eurographics 2005 (the adaptive key). [DOI](https://doi.org/10.1111/j.1467-8659.2005.00888.x) | `adaptive_key`, `photometry.hpp`, `exposure_average.slang` (R22.2.1) |
| 🔧 | **Exposure compensation for golden hour and dusk** — Unreal Engine's auto exposure biases exposure by a curve ("Exposure Compensation Curve" of its post-process settings); the amount follows photographic practice: the ANSI exposure guide (ANSI PH2.7-1986) exposes "sunsets and skylines" at EV100 12–14 against 15 for a sunlit scene. Here the curve runs over the estimated ambient illuminance on open ground (`ambient_illuminance.hpp`, a table cooked from the Bruneton transmittance and sky-irradiance LUTs), knees at the reference sun's illuminance at +6° (golden hour), 0° (sunset) and −6° (civil twilight), since a shaded scene under a high sun meters like a sunset and a bright authored low sun is lit like a day; incident EV100 per the ISO 2720 incident-meter calibration (C = 250). [Unreal docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) · [exposure value tables](https://en.wikipedia.org/wiki/Exposure_value#EV_as_an_indicator_of_camera_settings) | `dusk_compensation_ev` (`photometry.hpp`, `ambient_illuminance.hpp`, `exposure_average.slang`; #211) |
| 🔧 | **Automatic Exposure Using a Luminance Histogram** — Opsenica, 2019 (log-luminance histogram built and reduced in compute shaders), and Unreal Engine's histogram eye adaptation (percentile window, EV100 range). [blog](https://bruop.github.io/exposure/) · [Unreal docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) | `exposure_histogram.slang`, `exposure_average.slang` (percentile metering, R22.2.1) |
| 🔧 | **Centre-weighted metering** — the metering mode of film and digital cameras (more weight on the centre of the frame, which holds the subject), as Unreal Engine's auto-exposure metering mask applies it. [Unreal docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) · [Cambridge in Colour: camera metering](https://www.cambridgeincolour.com/tutorials/camera-metering.htm) | `metering_weight` (`photometry.hpp`, `exposure_histogram.slang`; #142) |
| ✅ | **High Quality Temporal Supersampling** — Karis, SIGGRAPH 2014. [course page](https://advances.realtimerendering.com/s2014/) | `assets/shaders/taa.slang`; its closest-depth (3x3) dilation is `lib/depth_footprint.slang`, shared with DoF and motion blur after TAAU (#115) |
| ✅ | **An Excursion in Temporal Supersampling** — Salvi, GDC 2016 (variance clipping). [PDF](https://developer.download.nvidia.com/gameworks/events/GDC2016/msalvi_temporal_supersampling.pdf) | `taa.slang` |
| ✅ | **Temporal AA and the Quest for the Holy Trail** — López, 2022. Approachable TAA overview. [blog](https://www.elopezr.com/temporal-aa-and-the-quest-for-the-holy-trail/) | `taa.slang`; TAAU upscaler (R11) |
| ✅ | **Next Generation Post Processing in Call of Duty: Advanced Warfare** — Jimenez, SIGGRAPH 2014 (bloom, motion blur, DoF, interleaved gradient noise). [iryoku.com](https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/) | `bloom_down.slang`; R20: `dof_*.slang` (CoC tiles, near/far gather, composite), `motion_blur*.slang` sampling and IGN jitter (#79); velocity / depth read at the closest-depth sample, `lib/depth_footprint.slang` (#115); R9.4.2: the LOD crossfade dither (`lib/instancing.slang` `lod_dither_noise`, `src/renderer/instance_lod.cpp`) |
| ✅ | **ACES Filmic Tone Mapping Curve** — Narkowicz, 2016. [blog](https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/) | `assets/shaders/lib/color.slang` (`AcesTonemapper`), CPU reference `src/renderer/color_grading.cpp` |
| 🔧 | **AgX** — Sobotka's view transform as Blender 4 ships it, and **Minimal AgX implementation** (iolite). [AgX](https://github.com/sobotka/AgX) · [minimal implementation](https://iolite-engine.com/blog_posts/minimal_agx_implementation) | R20 `AgxTonemapper` in `lib/color.slang`, CPU reference in `color_grading.cpp` (#79) |
| 🔧 | **A Reconstruction Filter for Plausible Motion Blur** — McGuire, Hennessy, Bukowski & Osman, I3D 2012 (TileMax / NeighborMax, cone and cylinder weights, soft depth comparison). [PDF](https://casual-effects.com/research/McGuire2012Blur/McGuire12Blur.pdf) | R20 `motion_blur_tiles.slang`, `motion_blur_neighbor.slang`, `motion_blur.slang` (#79) |
| 🔧 | **A Fast and Stable Feature-Aware Motion Blur Filter** — Guertin, McGuire & Nowrouzezahrai, HPG 2014 (alternate sampling along the pixel's own vector). [project page](https://casual-effects.com/research/Guertin2013MotionBlur/) | R20 `motion_blur.slang` (#79) |
| 🔧 | **Khronos PBR Neutral Tone Mapper** — Khronos 3D Commerce, 2024. [specification](https://github.com/KhronosGroup/ToneMapping/tree/main/PBR_Neutral) | R20 `PbrNeutralTonemapper` in `lib/color.slang`, CPU reference in `color_grading.cpp` (#79) |
| 🔧 | **ACEScct — A Quasi-Logarithmic Encoding of ACES Data** — Academy S-2016-001. [ACES documentation](https://docs.acescentral.com/) | R20 grading (contrast, lift / gamma / gain) in `lib/color.slang` and `color_grading.cpp` (#79) |
| 🔧 | **Chromatic adaptation** (von Kries in Bradford LMS) — Lindbloom; and **Planckian locus approximation** — Krystek, *Color Res. Appl.* 1985. [Lindbloom](http://www.brucelindbloom.com/index.html?Eqn_ChromAdapt.html) | R20 white balance, `color_grading.cpp` `white_balance_matrix` (#79) |
| 🔧 | **Cube LUT Specification 1.0** — Adobe, 2013 (the `.cube` text format Resolve also writes). | R20 look LUTs: parser `src/asset/cube_lut.cpp` (#79) |
| ✅ | **Stochastic Screen-Space Reflections** — Stachowiak, SIGGRAPH 2015. [EA](https://www.ea.com/frostbite/news/stochastic-screen-space-reflections) | `assets/shaders/ssr_trace.slang`, `ssr_resolve.slang` (ray reuse), `ssr_temporal.slang`; `src/renderer/ssr_pass.cpp` |
| ✅ | **Sampling the GGX Distribution of Visible Normals** — Heitz, JCGT 2018. [JCGT](https://jcgt.org/published/0007/04/01/) | SSR ray directions: `lib/ssr_common.slang` (`ssr_sample_vndf`) |
| ✅ | **Hi-Z Screen-Space Cone-Traced Reflections** — Uludag, GPU Pro 5, 2014; with the min-Z traversal of **AMD FidelityFX SSSR**. [FidelityFX SSSR](https://gpuopen.com/fidelityfx-sssr/) | SSR Hi-Z march: `assets/shaders/ssr_trace.slang` (`hiz_march`) over R12's pyramid |
| ✅ | **Building an Orthonormal Basis, Revisited** — Duff, Burgess, Christensen, Hery, Kensler, Liani, Villemin, JCGT 2017. [JCGT](https://jcgt.org/published/0006/01/01/) | `lib/ssr_common.slang` (`ssr_basis`), `lib/particle_common.slang`, `src/renderer/particles.cpp` |

## Transparency, particles & VFX

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Weighted Blended Order-Independent Transparency** — McGuire & Bavoil, JCGT 2013. [JCGT](https://jcgt.org/published/0002/02/09/) | `particle_draw.slang`, `particle_composite.slang` (R10.3 GPU particles, #26 in the merge train) |
| ✅ | **A Phenomenological Scattering Model for Order-Independent Transparency** — McGuire & Mara, I3D 2016. [PDF](https://research.nvidia.com/sites/default/files/pubs/2016-02_A-Phenomenological-Scattering/McGuire2016Transparency.pdf) | Coloured shadows through glass and blended casters: `shadow_material.slang` translucency map (#70) |
| 🔧 | **Holy Smoke! Faster Particle Rendering Using DirectCompute** — Thomas (AMD), AMD/Microsoft Developer Day, Stockholm 2014; follows his GDC 2014 talk *Compute-Based GPU Particle Systems*. The canonical GPU particle architecture: dead/alive lists, compute emit + simulate, depth-buffer collisions, GPU sort, tiled compute rendering. [slides](https://www.slideshare.net/slideshow/holy-smoke-faster-particle-rendering-using-direct-compute-by-gareth-thomas/35656271) · [GDC Vault](https://gdcvault.com/play/1020002/Advanced-Visual-Effects-with-DirectX) · [GPUParticles11 sample](https://gpuopen.com/learn/gpuparticles11-directx-11-sdk-sample/) | R10.3 GPU particles: compute emit / simulate / compact, depth collisions (#26) |
| 🔧 | **GPU-based particle simulation** — Turánszki (Wicked Engine blog), 2017. A readable end-to-end implementation with indirect-argument buffers. [wickedengine.net](https://wickedengine.net/2017/11/gpu-based-particle-simulation) | R10.3 (#26) |
| 🔧 | **Soft Particles** — Lorach (NVIDIA), 2007 whitepaper. Depth-fade where sprites meet geometry. [PDF](https://developer.download.nvidia.com/whitepapers/2007/SDK10/SoftParticles_hi.pdf) | Soft-particle fade in `particle_draw.slang` (#26) |
| 🗺 | **High-Speed, Off-Screen Particles** — Cantlay, GPU Gems 3 ch. 23 (2007). Low-resolution particle rendering to bound fill rate. [online](https://developer.nvidia.com/gpugems/gpugems3/part-iv-image-effects/chapter-23-high-speed-screen-particles) | Particle fill-rate budget (not scoped on the ROADMAP yet) |
| 🗺 | **Programmable VFX with Unreal Engine's Niagara** — Wyeth Johnson (Epic), GDC 2018, the talk that introduced Niagara's modular emitter stack. [session page](https://www.unrealengine.com/events/gdc2018/programmable-vfx-with-unreal-engine-s-niagara) · [Niagara enhancements and samples (Epic tech blog, 2018)](https://www.unrealengine.com/en-US/tech-blog/niagara-enhancements-and-sample-overview) | R18 VFX graph (Niagara-class) |
| 🗺 | **Niagara documentation** — Epic. Systems, emitters, modules and parameters; the model R18 follows. [Overview of Niagara Effects](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-niagara-effects-for-unreal-engine) | R18 |
| 🗺 | **Visual Effect Graph manual** — Unity. The other production node-graph GPU VFX system; its contexts/blocks model is a useful comparison. [docs.unity3d.com](https://docs.unity3d.com/Packages/com.unity.visualeffectgraph@17.2/manual/toc.html) | R18 |
| 🗺 | **Curl-Noise for Procedural Fluid Flow** — Bridson, Hourihan, Nordenstam, SIGGRAPH 2007. Divergence-free turbulence for smoke and sparks without a simulation. [PDF](https://www.dneg.com/wp-content/uploads/2022/11/2007.pdf) · [ACM](https://doi.org/10.1145/1239451.1239497) | R18 update modules (turbulence; not in R18's scope list yet); cloud distortion (clouds v2) |
| 🗺 | **Real-Time Fluid Dynamics for Games** — Stam, GDC 2003 (stable fluids, with full C source). [Autodesk Research](https://www.research.autodesk.com/publications/real-time-fluid-dynamics-for-games/) | Local smoke/fire grids (beyond R18's current scope) |
| 🗺 | **Real-Time Simulation and Rendering of 3D Fluids** — Crane, Llamas, Tariq, GPU Gems 3 ch. 30 (2007). [online](https://developer.nvidia.com/gpugems/gpugems3/part-v-physics-simulation/chapter-30-real-time-simulation-and-rendering-3d-fluids) | Local smoke/fire grids (beyond R18's current scope) |
| 🗺 | **Position Based Fluids** — Macklin & Müller, SIGGRAPH 2013; **Unified Particle Physics for Real-Time Applications** — Macklin, Müller, Chentanez, Kim, SIGGRAPH 2014. [PBF (dblp)](https://dblp.uni-trier.de/rec/journals/tog/MacklinM13.html) · [Unified (PDF)](https://matthias-research.github.io/pages/publications/flex.pdf) | Particle fluids (beyond R18's current scope) |

## Terrain, scattering & foliage

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Fast Hydraulic Erosion Simulation and Visualization on GPU** — Mei, Decaudin, Hu, Pacific Graphics 2007 (virtual pipes). [HAL](https://hal.archives-ouvertes.fr/inria-00402079) | `src/terrain/grid_erosion.cpp`, `include/engine/terrain/generator.hpp` |
| 🔧 | **Continuous Distance-Dependent Level of Detail for Rendering Heightmaps (CDLOD)** — Strugar, *Journal of Graphics, GPU, and Game Tools* 14(4), 2009: a quadtree selected by 3D distance against per-level ranges, vertices morphed toward the next level's grid so nothing pops and neighbours never crack. [paper + code](https://github.com/fstrugar/CDLOD) | R27.2 far-field LOD: `include/engine/terrain/cdlod.hpp` (CPU reference), `terrain_lod_select.slang` (GPU selection), `lib/terrain_cdlod.slang` (morph, composite height) (#183) |
| 🔧 | **Precomputed Atmospheric Scattering** — Bruneton & Neyret, EGSR 2008: the planet as a sphere of ground radius under the atmosphere, viewed from a point on (or above) its surface. [paper](https://inria.hal.science/inria-00288758) | R27.2 far-field curvature on the atmosphere's planet: `cdlod_curvature_drop` (`include/engine/terrain/cdlod.hpp`, `lib/terrain_cdlod.slang`) (#183) |
| 🔧 | **Geometry Clipmaps: Terrain Rendering Using Nested Regular Grids** — Losasso & Hoppe, SIGGRAPH 2004: camera-centred nested levels of a height pyramid, each twice (here four times) the extent of the last, blended at their borders. [paper](https://hhoppe.com/geomclipmap.pdf) | R27.2 far-field levels: `include/engine/terrain/far_field.hpp`, `height_pages.hpp` (#183) |
| ✅ | **A floating-point technique for extending the available precision** — Dekker, Numerische Mathematik 18, 1971 (exact products by Veltkamp splitting) and **Adaptive Precision Floating-Point Arithmetic and Fast Robust Geometric Predicates** — Shewchuk, Discrete & Computational Geometry 18, 1997 (TwoSum expansions, exact signs). [Shewchuk PDF](https://people.eecs.berkeley.edu/~jrs/papers/robustr.pdf) | Correctly rounded square roots shared by the terrain edit CPU reference and GPU kernels: `include/engine/terrain/edit_math.hpp`, `assets/shaders/terrain_edit.slang` |
| ✅ | **2D distance functions** — Quilez (circle, segment, sdPolygon with its division-free winding test). [iquilezles.org](https://iquilezles.org/articles/distfunctions2d/) | Terrain edit stamp coverage (G19.1): `src/terrain/edits.cpp`, `assets/shaders/terrain_edit.slang` |
| ✅ | **HeightFieldShape::SetHeights** — Jolt Physics documentation: in-place height-field updates with reserved min/max height range. [jrouwe.github.io](https://jrouwe.github.io/JoltPhysics/class_height_field_shape.html) | Region-limited terrain edit refresh of the play world: `src/physics/physics_world.cpp` (`update_height_field`) |
| ✅ | **Interactive Terrain Modeling Using Hydraulic Erosion** — Šťava, Beneš, Brisbin & Křivánek, SCA 2008 (depth-limited sediment capacity, layered material). [ACM](https://dl.acm.org/doi/10.5555/1632592.1632622) | `src/terrain/grid_erosion.cpp` (vista erosion blocks, R27.1) |
| ✅ | **Large Scale Terrain Generation from Tectonic Uplift and Fluvial Erosion** — Cordonnier, Braun, Cani, Beneš, Galin, Peytavie & Guérin, Eurographics 2016 (stream power with uplift). [HAL](https://hal.science/hal-01262376) | `src/terrain/world_map.cpp` (R27.1 world pass) |
| ✅ | **A very efficient O(n), implicit and parallel method to solve the stream power equation governing fluvial incision and landscape evolution** — Braun & Willett, Geomorphology 2013. [Elsevier](https://doi.org/10.1016/j.geomorph.2012.10.008) | Implicit receiver update in `world_map.cpp` height_row (Jacobi form) |
| ✅ | **Large-scale terrain authoring through interactive erosion simulation** — Schott, Paris, Guérin, Galin & Peytavie, ACM TOG 2023 (stream power on the GPU with parallel drainage sweeps). [HAL](https://hal.science/hal-04049125) | Jacobi-form sweeps of the world pass, `src/terrain/world_map.cpp` (R27.1) |
| ✅ | **Calculating catchment area with divergent flow based on a regular grid** — Freeman, Computers & Geosciences 1991 (multiple-flow-direction routing; Holmgren 1994 for the exponent). [Elsevier](https://doi.org/10.1016/0098-3004(91)90048-I) | MFD routing in `world_map.cpp` flow_weight |
| ✅ | **Texturing & Modeling: A Procedural Approach** — Ebert, Musgrave et al., 3rd ed. 2003, ch. 16 (ridged multifractal terrain). | Ridged detail in `src/terrain/vista_synth.cpp` |
| ✅ | **Value / gradient noise derivatives** and **terrain raymarching** — Quilez (iquilezles.org): analytic noise gradients and derivative-damped FBM. [articles](https://iquilezles.org/articles/morenoise/) | `src/terrain/noise.hpp` sample_grad, `vista_synth.cpp` damping |
| ✅ | **Eroded Terrain Noise** — Clay John, Shadertoy 2020; refined as **Fast and Gorgeous Erosion Filter** — Rune Skovbo Johansen, 2025 (downslope-aligned gully noise steered by the gradient). [Shadertoy](https://www.shadertoy.com/view/MtGcWh) · [runevision.com](https://blog.runevision.com/) | Gully filter in `vista_synth.cpp` / `lib/terrain_vista_common.slang` |
| ✅ | **Fast Poisson Disk Sampling in Arbitrary Dimensions** — Bridson, SIGGRAPH 2007 sketch. [PDF](https://www.cs.ubc.ca/~rbridson/docs/bridson-siggraph07-poissondisk.pdf) | `src/scene/scatter.cpp` |
| ✅ | **Shape Distributions** — Osada, Funkhouser, Chazelle & Dobkin, ACM TOG 21(4), 2002, §4.2 (area-weighted triangle choice and uniform points in a triangle via √r₁). [DOI](https://doi.org/10.1145/571647.571648) | R9.5 surface scatter: `src/scene/scatter_surface.cpp` |
| ✅ | **Stochastic Sampling in Computer Graphics** — Cook, ACM TOG 5(1), 1986 (Poisson-disc dart throwing). [DOI](https://doi.org/10.1145/7529.8927) | R9.5 brush strokes: `src/scene/scatter_brush.cpp` |
| ✅ | **PCG: A Family of Simple Fast Space-Efficient Statistically Good Algorithms for Random Number Generation** — O'Neill, HMC-CS-2014-0905, 2014. [pcg-random.org](https://www.pcg-random.org/paper.html) | Scatter's platform-independent generator: `src/scene/scatter_random.hpp` |
| ✅ | **Fast Splittable Pseudorandom Number Generators** — Steele, Lea & Flood, OOPSLA 2014 (SplitMix64). [DOI](https://doi.org/10.1145/2660193.2660195) | Per-candidate draws of every scatter domain: `src/scene/scatter_random.hpp` |
| ✅ | **Hash Functions for GPU Rendering** — Jarzynski & Olano, JCGT 2020 (pcg3d). [JCGT](https://jcgt.org/published/0009/03/02/) | `lib/pcg.slang` / `include/engine/core/pcg.hpp` (bit-identical): grass placement, R25.2 seasonal tree spread and leaf drop (`lib/seasonal.slang`) |
| 🔧 | **Vegetation Procedural Animation and Shading in Crysis** — Sousa, GPU Gems 3 ch. 16 (2007): main bending with length preservation, detail bending of branches and leaf edges by smoothed triangle waves, back-face leaf translucency. [online](https://developer.nvidia.com/gpugems/gpugems3/part-iii-rendering/chapter-16-vegetation-procedural-animation-and-shading-crysis) | Foliage wind (R14.2): `lib/foliage_wind.slang` / `src/renderer/foliage_wind.cpp` (CPU twin), per-instance root wind `foliage_wind_sample.slang` (R13 wind field, #64) |
| 🔧 | **GPU-Generated Procedural Wind Animations for Trees** — Zioma, GPU Gems 3 ch. 6 (2007): trees swaying around the wind's mean bend at their natural frequency. [online](https://developer.nvidia.com/gpugems/gpugems3/part-i-geometry/chapter-6-gpu-generated-procedural-wind-animations-trees) | The sway of the main bend, `foliage_wind_position` (R14.2) |
| 🔧 | **Energy-Conserving Wrapped Diffuse** — McAuley, 2011: (n·l + w) / (1 + w)² keeps a wrapped Lambert lobe's energy. [blog](http://blog.stevemcauley.com/2011/12/03/energy-conserving-wrapped-diffuse/) | Foliage back lighting, `foliage_transmission` in `lib/diffuse_transmission.slang` (R14.2) |
| 🔧 | **Diffuse radiation in the Galaxy** — Henyey & Greenstein, Astrophysical Journal 93 (1941): the one-parameter anisotropic phase function. [ADS](https://ui.adsabs.harvard.edu/abs/1941ApJ....93...70H) | The foliage model's forward-scatter lobe, normalised over the exit hemisphere (`foliage_hg_norm`, R14.2) |
| 🔧 | **PROSPECT: A model of leaf optical properties spectra** — Jacquemoud & Baret, Remote Sensing of Environment 34 (1990): leaf reflectance and transmittance spectra are close in the visible. [Elsevier](https://doi.org/10.1016/0034-4257(90)90100-Z) | Foliage transmission tinted by the albedo (R14.2) |
| 🗺 | **GPU-Based Procedural Placement in Horizon Zero Dawn** — van Muijden, GDC 2017. [Guerrilla](https://www.guerrilla-games.com/read/gpu-based-procedural-placement-in-horizon-zero-dawn) | R14 biome placement |
| 🔧 | **Stochastic Simplification of Aggregate Detail** — Cook, Halstead, Planck & Ryu, SIGGRAPH 2007 (Pixar): keep a random subset of the elements of foliage / fur and scale the survivors to preserve area. [Pixar](https://graphics.pixar.com/library/StochasticSimplification) | `quat-cook --simplify` card thinning, `src/cook/mesh_simplify.cpp` (#91); grass distance + pixel-footprint thinning with width compensation (`grass_footprint_keep`, #119); nested per-level thinning of `--lods`, `src/cook/mesh_lods.cpp` (R17.1) |
| ✅ | **Procedural Grass in 'Ghost of Tsushima'** — Eric Wohllaib (Sucker Punch), GDC 2021 Advanced Graphics Summit: GPU-generated blades in clumps sharing height / facing / lean, Bézier blade shape with rounded normals, per-blade colour variation, blades blending into the terrain albedo, density LOD with widening. [GDC Vault](https://gdcvault.com/) (search the title) | Grass v2: `lib/grass_common.slang` (clump traits), `grass.slang`, `grass_generate.slang` (root tint), `grass_ground.slang` (#119) |
| ✅ | **Approximating Translucency for a Fast, Cheap and Convincing Subsurface-Scattering Look** — Barré-Brisebois & Bouchard (EA DICE), GDC 2011: back-lit translucency from a normal-distorted light vector, pow(saturate(dot(V, -(L + N·δ))), p). [GDC Vault](https://gdcvault.com/) (search the title) | Diffuse transmission's forward-scatter lobe, `lib/diffuse_transmission.slang` (#164) |
| ✅ | **Leaf BRDF measurements and model for specular and diffuse components differentiation** — Bousquet, Lachérade, Jacquemoud & Moya, Remote Sensing of Environment 98 (2005): leaf cuticle specular is a broad microfacet lobe. | Grass blade roughness (`grass.slang`, #164) |
| ✅ | **A Cellular Texture Basis Function** — Worley, SIGGRAPH 1996: nearest feature point of a jittered grid, searched over the neighbouring cells. [ACM](https://dl.acm.org/doi/10.1145/237170.237267) | Grass clump centres (`grass_clump`, #119) |
| 🔧 | **Surface Simplification Using Quadric Error Metrics** — Garland & Heckbert, SIGGRAPH 1997; the edge-collapse metric behind meshoptimizer's simplifier (with attribute error). [CMU](https://www.cs.cmu.edu/~garland/quadrics/) | `quat-cook --simplify` solid meshes, `src/cook/mesh_simplify.cpp` (#91); solid levels of `--lods`, `src/cook/mesh_lods.cpp` (R17.1) |
| 🔧 | **meshoptimizer: Simplification** — Kapoulkine, meshoptimizer library documentation (attribute-aware `meshopt_simplifyWithAttributes`, sloppy simplification, LOD chains and error scale). [GitHub](https://github.com/zeux/meshoptimizer#simplification) | `quat-cook --simplify` / `--lods`, `src/cook/mesh_simplify.cpp`, `src/cook/mesh_lods.cpp` (R17.1) |
| 🗺 | **Octahedral Impostors** — Brucks, 2018. [shaderbits.com](https://shaderbits.com/blog/octahedral-impostors) | R14 far-field trees |
| 🔧 | **Finding Next Gen: CryEngine 2** — Mittring, SIGGRAPH 2007 course (terrain layer blending by height). [PDF](https://developer.amd.com/wordpress/media/2012/10/Chapter8-Mittring-Finding_NextGen_CryEngine2.pdf) | Layered terrain material, height blend: `assets/shaders/lib/terrain_material.slang`, `src/terrain/material.cpp` (R26.1) |
| 🔧 | **Advanced Terrain Texture Splatting** — Mishkinis, 2013 (the N-layer height + weight "height lerp"). [Gamasutra / Game Developer](https://www.gamedeveloper.com/programming/advanced-terrain-texture-splatting) | `terrain_height_blend` / `height_blend` (R26.1) |
| 🔧 | **High-Performance By-Example Noise using a Histogram-Preserving Blending Operator** — Heitz & Neyret, HPG 2018 (stochastic texturing). [HAL](https://hal.inria.fr/hal-01824773) | Tiling break-up of the terrain layers (R26.1), in the hex-tiling form below |
| 🔧 | **Practical Real-Time Hex-Tiling** — Mikkelsen, JCGT 11(2), 2022. [JCGT](https://jcgt.org/published/0011/03/05/) | `sample_hex` in `lib/terrain_material.slang` (height-weighted variant) |
| 🔧 | **Normal Mapping for a Triplanar Shader** — Golus, 2017 (whiteout blend, axis sign handling). [Medium](https://bgolus.medium.com/normal-mapping-for-a-triplanar-shader-10bf39dca05a) | Triplanar terrain layers on steep slopes, `lib/terrain_material.slang` |
| 🔧 | **Calculating catchment area with divergent flow based on a regular grid** — Freeman, Computers & Geosciences 17(3), 1991 (multiple-flow-direction accumulation); contour-length weights after Quinn et al., Hydrological Processes 1991. [DOI](https://doi.org/10.1016/0098-3004(91)90048-I) | Per-tile flow / wetness for the terrain material: `assets/shaders/terrain_attributes.slang`, `terrain_attributes_reference` (R26.1); drainage lines fill with standing water after hollows: `terrain_puddle_height` in `lib/standing_water.slang` (R14.1) |
| 🔧 | **DONTNOD Physically Based Rendering Chart** — Lagarde, 2014 (measured albedo of common materials: fresh snow 0.80–0.90, bare soil, grass, sand). [blog](https://seblagarde.wordpress.com/2014/04/14/dontnod-physically-based-rendering-chart-for-unreal-engine-4/) | Albedo calibration of the terrain texture sets: `AlbedoCalibration` in `engine/cook/terrain_layer.hpp`, targets in `assets/terrain/layers.json` (#156) |
| 🔧 | **Hashed Alpha Testing** — Wyman & McGuire, I3D 2017. [NVIDIA Research](https://research.nvidia.com/publication/2017-02_hashed-alpha-testing) | `hashed_alpha_threshold` in `lib/alpha_test.slang`: TAA-resolved foliage coverage, shadows included (R26.3) |
| 🔧 | **Anti-aliased Alpha Test: The Esoteric Alpha To Coverage** — Golus, 2017 (alpha sharpened by its screen-space derivative). [Medium](https://bgolus.medium.com/anti-aliased-alpha-test-the-esoteric-alpha-to-coverage-8b177335ae4f) | `alpha_pixel_coverage` in `lib/alpha_test.slang` (R26.3) |
| ✅ | **Computing Alpha Mipmaps** — Castaño, 2010 (coverage-preserving alpha mips). [blog](http://the-witness.net/news/2010/09/computing-alpha-mipmaps/) | `src/asset/alpha_coverage.cpp` (R12.11), at load and in `quat-cook` |
| ✅ | **Hash without Sine** — Hoskins, 2014 (sin-free GPU hashes). [Shadertoy](https://www.shadertoy.com/view/4djSRW) | `lib/alpha_test.slang`, `lib/terrain_material.slang` |

## Procedural building, curves & geometry

Design: [`docs/design/cozy-builder.md`](../design/cozy-builder.md) (engine
items G18, R23, R9.5, G19, R24; the Cozy Builder game, G16).

| | Reading | In quat-3d |
|---|---|---|
| 🗺 | **Rendering Tiny Glades With Entirely Too Much Ray Marching** — Stachowiak (Pounce Light), Graphics Programming Conference 2024. GI, GPU-driven rendering, tilt-shift DoF, stable shadows under a moving sun. [video](https://www.youtube.com/watch?v=jusWW2pPnA0) · [GPC 2024 archive](https://graphicsprogrammingconference.com/archive/2024/) | Reference look for G16; R20 DoF, R12 CSM, R15 GI |
| 🗺 | **Tiny Glade Developers on Bevy, Proceduralism, Publishers & Cozy Games** — Opara & Stachowiak, 80.lv interview. Rule-authored, real-time (GPU) procedural generation; brush-painted paths. [80.lv](https://80.lv/articles/exclusive-tiny-glade-developers-discuss-bevy-proceduralism-publishers-cozy-games) · dev clips: [walls](https://80.lv/articles/anastasia-opara-s-procedural-wall-generator-upgraded), [glued buildings](https://80.lv/articles/this-upcoming-game-lets-you-procedurally-glue-buildings-together), [tower roofs](https://80.lv/articles/a-look-at-procedural-tower-roofs-in-tiny-glade), [windows](https://80.lv/articles/procedural-windows-in-pounce-light-s-tiny-glade-get-an-upgrade/) | G16 intent-vs-derived model and feature set |
| 🗺 | **Functional Symbiosis of Art Direction and Proceduralism** — Opara (EA SEED), CEDEC 2018. [PDF](https://media.contentapi.ea.com/content/dam/ea/seed/presentations/cedec-2018-functional-symbiosis-of-art-direction-and-proceduralism.pdf) | G16 hand-authored rule philosophy |
| 🗺 | **Organic Towns from Square Tiles** — Stålberg, IndieCade Europe 2019 (Townscaper's irregular grid and topology-driven module choice). [Game Developer summary](https://www.gamedeveloper.com/game-platforms/how-townscaper-works-a-story-four-games-in-the-making) | Considered for G16 and rejected (gridless); its idea survives in G16.2's junction rules on a curve graph |
| 🔧 | **A Novel Type of Skeleton for Polygons** — Aichholzer, Aurenhammer, Alberts, Gärtner, J.UCS 1995. The straight skeleton, the canonical roof over a polygon. [J.UCS](https://doi.org/10.3217/jucs-001-12-0752) | R23.1 `src/geometry/straight_skeleton.cpp`, `roof.cpp`; G16.3 roofs |
| 🔧 | **Straight Skeleton Implementation** — Felkel & Obdržálek, SCCG 1998 (the event algorithm; known to be incorrect in corner cases). [PDF](https://www.sthu.org/misc/SKRW14/papers/Felkel_1998_StraightSkeletonImplementation.pdf) | R23.1 edge / split events, `src/geometry/skeleton_wavefront.cpp` |
| 🔧 | **On Implementing Straight Skeletons: Challenges and Experiences** — Eder, Held, Palfrader, SoCG 2020. Robustness and exact arithmetic. [LIPIcs](https://doi.org/10.4230/LIPIcs.SoCG.2020.38) | R23.1 simultaneous events, straight vertices, fuzz tests (`tests/geometry/straight_skeleton_test.cpp`) |
| 🔧 | **Interactive Architectural Modeling with Procedural Extrusions** — Kelly & Wonka, ACM TOG 30(2), 2011. Weighted skeletons: gables, mixed pitches; the generalised intersection event. [DOI](https://doi.org/10.1145/1944846.1944854) | R23.1 weights and event resolution (`skeleton_wavefront.cpp`), roofs (`roof.cpp`); G16.3 gable and mansard roofs |
| 🗺 | **Procedural Modeling of Buildings** — Müller, Wonka, Haegler, Ulmer, Van Gool, SIGGRAPH 2006 (CGA shape grammar). [DOI](https://doi.org/10.1145/1141911.1141931) | G16.3 façade split rules (bays, doors, windows) |
| 🗺 | **Instant Architecture** — Wonka, Wimmer, Sillion, Ribarsky, SIGGRAPH 2003 (split grammars). [DOI](https://doi.org/10.1145/882262.882324) | G16.3 façade rules |
| 🔧 | **Computation of Rotation Minimizing Frames** — Wang, Jüttler, Zheng, Liu, ACM TOG 27(1), 2008 (double reflection). [DOI](https://doi.org/10.1145/1330511.1330513) | G18.1 `rotation_minimising` frames: `src/spline/frames.cpp`; R9.5 `frame`-aligned curve scatter: `src/scene/scatter_curve.cpp`; R23.1 sweeps: `src/geometry/frames.cpp` |
| 🔧 | **Parameterization and applications of Catmull-Rom curves** — Yuksel, Schaefer, Keyser, Computer-Aided Design 43(7), 2011 (centripetal Catmull-Rom). [project page](https://cemyuksel.com/research/catmullrom_param/) · [DOI](https://doi.org/10.1016/j.cad.2010.08.008) | G18.1 default spline kind: `src/spline/segments.cpp` |
| 🔧 | **Moving Along a Curve with Specified Speed** — Eberly, Geometric Tools, 2008 (arc-length tables inverted by Newton steps with a bisection fallback). | G18.1 arc length and even spacing: `src/spline/curve.cpp` |
| 🔧 | **Trimming local and global self-intersections in offset curves/surfaces using distance maps** — Seong, Elber, Kim, Computer-Aided Design 38(3), 2006. | G18.1 offset trimming (exact closest-point distance instead of a map): `src/spline/offset.cpp` |
| 🔧 | **An Algorithm for Automatically Fitting Digitized Curves** — Schneider, Graphics Gems (1990). | G18.3 stroke capture: `src/spline/stroke_fit.cpp` |
| 🔧 | **Algorithms for the Reduction of the Number of Points Required to Represent a Digitized Line or its Caricature** — Douglas & Peucker, The Canadian Cartographer 10(2), 1973 (with Ramer 1972: polyline simplification). | G18.3 stroke capture: `src/spline/stroke_fit.cpp`; G16.3 footprint simplification |
| 🔧 | **Simulation of Wrinkled Surfaces Revisited** — Mikkelsen, 2008 (MikkTSpace tangents); the reference implementation is [mmikk/MikkTSpace](https://github.com/mmikk/MikkTSpace). | R23.1 `src/geometry/tangents.cpp` (vendored in `src/geometry/vendor/mikktspace`) |
| 🗺 | **An Ivy Generator** — Luft, 2007 (growth by direction, randomness and adhesion). [project page](https://graphics.uni-konstanz.de/~luft/ivy_generator/) | G16.4 ivy |
| 🗺 | **Screen Space Decals in Warhammer 40,000: Space Marine** — Kim, SIGGRAPH 2012 talks. | R24 decals |
| 🔧 | **Clipper2** — Johnson (polygon clipping and offsetting, Boost licence) and **earcut.hpp** — Mapbox (ear-clipping triangulation, ISC). [Clipper2](https://github.com/AngusJohnson/Clipper2) · [earcut.hpp](https://github.com/mapbox/earcut.hpp) | R23.1 `src/geometry/polygon.cpp`, `triangulate.cpp` |
| 🔧 | **A Generic Solution to Polygon Clipping** — Vatti, CACM 35(7), 1992. The sweep-line clipping Clipper2 implements. [DOI](https://doi.org/10.1145/129902.129906) | R23.1 booleans / offsets via Clipper2 |
| 🔧 | **Triangulation by Ear Clipping** — Eberly, Geometric Tools, 2002; and **FIST: Fast Industrial-Strength Triangulation of Polygons** — Held, Algorithmica 30(4), 2001. Ear clipping with hole bridging, as earcut does it. [Eberly (PDF)](https://www.geometrictools.com/Documentation/TriangulationByEarClipping.pdf) · [Held DOI](https://doi.org/10.1007/s00453-001-0028-4) | R23.1 `src/geometry/triangulate.cpp` |
| 🔧 | **Weighted Straight Skeletons in the Plane** — Biedl, Held, Huber, Kaaser, Palfrader, CGTA 48(2), 2015. Where weighted skeletons are ambiguous (adjacent parallel edges of different weight): refused with an error. [DOI](https://doi.org/10.1016/j.comgeo.2014.08.006) | R23.1 `skeleton_wavefront.cpp` |
| 🔧 | **Computing Vertex Normals from Polygonal Meshes** — Thürmer & Wüthrich, Journal of Graphics Tools 3(1), 1998 (angle-weighted normals). [DOI](https://doi.org/10.1080/10867651.1998.10487487) | R23.1 crease normals, `src/geometry/weld_normals.cpp` |
| 🔧 | **Linear-Speed Vertex Cache Optimisation** — Forsyth, 2006, as implemented by meshoptimizer (Kapoulkine). [article](https://tomforsyth1000.github.io/papers/fast_vert_cache_opt.html) · [meshoptimizer](https://github.com/zeux/meshoptimizer) | R23.1 `src/geometry/optimize.cpp` |
| 🔧 | **fdlibm** — Sun Microsystems, 1993 (k_sin, k_cos, s_atan kernels), with **Software Manual for the Elementary Functions** — Cody & Waite, 1980 (range reduction). Deterministic trigonometry instead of libm, so meshes hash the same on every OS. [netlib fdlibm](https://www.netlib.org/fdlibm/) | R23.1 `src/geometry/det_math.cpp` |
| 🔧 | **An Image Synthesizer** — Perlin, SIGGRAPH 1985 (fractal noise sums) and **Improving Noise** — Perlin, SIGGRAPH 2002 (quintic fade). [DOI 1985](https://doi.org/10.1145/325165.325247) · [DOI 2002](https://doi.org/10.1145/566654.566636) | R23.1 stone displacement, `src/geometry/stone.cpp` |
| 🔧 | **Fast Splittable Pseudorandom Number Generators** — Steele, Lea, Flood, OOPSLA 2014 (SplitMix64). [DOI](https://doi.org/10.1145/2660193.2660195) | R23.1 seeded stones |

## Weather: rain, snow & lightning

ROADMAP R13.2 (precipitation): `engine/weather/precipitation.hpp`,
`rain_occlusion.hpp`, `lightning.hpp`, `precipitation_pass.hpp`.

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Artist-directable real-time rain rendering in city environments** — Tatarchuk, SIGGRAPH 2006 course *Advanced Real-Time Rendering in 3D Graphics and Games* (the ATI Toy Shop demo). The rain-occlusion map, composite rain layers, splashes. | `RainOcclusionPass`, the far sheets in `precipitation_draw.slang`, splash placement (R13.2) |
| 🔧 | **Shadow Mapping Summary – Part 1** — Castaño, 2013 (optimised PCF: a tent filter over the texel grid weighted by the sub-texel position) [ludicon.com](http://www.ludicon.com/castano/blog/articles/shadow-mapping-summary-part-1/); **Shadow Map Antialiasing** — Bunnell & Pellacini, *GPU Gems* ch. 11 (2004). | The rain-occlusion lookup `rain_exposure` in `lib/weather_surface.slang` |
| 🔧 | **Photorealistic rendering of rain streaks** — Garg & Nayar, SIGGRAPH 2006. A streak's brightness is the share of the exposure its drop spends in a pixel. [Columbia CAVE](https://www.cs.columbia.edu/CAVE/projects/rain_ren/) | Rain streak alpha in `precipitation_draw.slang` |
| 🔧 | **Rendering falling rain and snow** — Wang & Wade, SIGGRAPH 2004 sketch (scrolling textures on a double cone around the camera). | Far rain / snow sheets |
| 🔧 | **The distribution of raindrops with size** — Marshall & Palmer, J. Meteorology 5 (1948); **Doppler radar characteristics of precipitation at vertical incidence** — Atlas, Srivastava & Sekhon, Rev. Geophys. 11 (1973). Drop sizes and fall speeds. | `marshall_palmer_lambda`, `drop_terminal_velocity` |
| 🔧 | **Fall speeds and masses of solid precipitation particles** — Locatelli & Hobbs, JGR 79 (1974); **Snow size spectra and radar reflectivity** — Sekhon & Srivastava, J. Atmos. Sci. 27 (1970); **Fall patterns and fall velocities of rimed ice crystals / snowflakes** — Zikmunda & Vali, J. Atmos. Sci. 29 (1972). | Snowflake sizes, fall speeds and flutter |
| 🔧 | **Temperature and pressure dependence of the rain-snow phase transition over land and ocean** — Dai, GRL 35 (2008). | `snow_frequency`, sleet (`snow_share`) |
| 🔧 | **Water drop 3b – Physically based wet surfaces** — Lagarde, 2013 blog series. Wet porous surfaces darken and gloss; accumulated water: a height map below the flood level turns into a puddle. [seblagarde.wordpress.com](https://seblagarde.wordpress.com/2013/04/14/water-drop-3b-physically-based-wet-surfaces/) | `WetLayer` in `lib/weather_surface.slang`, written into the GBuffer before GTAO and SSR by `weather_gbuffer.slang` (`WeatherGBufferPass`, R14.1); the puddle height field in `lib/standing_water.slang`, shaped on terrain by its concavity and flow (#202) and read by the grass generator so blades give way to standing water (#255) |
| 🔧 | **Water drop 2b – Dynamic rain and its effects** — Lagarde, 2013 blog series. Rain ripples on puddles, wet surfaces; a puddle is a near-mirror (water's f0 0.02, calm-water gloss) whose look comes from the local reflections around it. [seblagarde.wordpress.com](https://seblagarde.wordpress.com/2013/01/03/water-drop-2b-dynamic-rain-and-its-effects/) | `rain_ripple_slope`, `WATER_F0` / `WATER_ROUGHNESS` in `lib/weather_surface.slang`; the wet surface goes into the GBuffer so SSR traces the puddle's mirror lobe (`weather_gbuffer.slang`, R14.1) |
| 🔧 | **Phone-wire AA** — Persson (Humus), 2011. Keep thin lines at least a pixel wide and move the coverage into alpha. | Rain streak width |
| 🔧 | **Visual simulation of lightning** — Reed & Wyvill, SIGGRAPH 1994 (random-walk channel with ~16 degree turns and branching). | `build_bolt` |
| 🔧 | **Allard's law** — the illuminance a point light gives through haze, E = I·T/d² with T = exp(−σd) (CIE S 017/E:2020 *ILV: International Lighting Vocabulary*; Middleton, *Vision through the Atmosphere*, 1952). A light outranges a dark object's Koschmieder visibility through its brightness, not a smaller extinction. | The bolt channel's attenuation and scattered halo in `precipitation_draw.slang` |
| 🔧 | **Lightning: Physics and Effects** — Rakov & Uman, Cambridge 2003 (return strokes 40-100 ms apart). | `lightning_flash` |
| 🔧 | **Acoustics of thunder: a quasilinear model for tortuous lightning** — Ribner & Roy, JASA 72 (1982). | `scripts/gen-thunder.py` |
| 🔧 | **On histogram-preserving blending for randomized texture tiling** — Burley, JCGT 2019; **High-performance by-example noise using a histogram-preserving blending operator** — Heitz & Neyret, HPG 2018. Variance-preserving blend of two noise layers. | The wind field's gust-lattice cross-fade (`wind_common.slang`) |
| 🔧 | **Water flow in Portal 2** — Vlachos, SIGGRAPH 2010 course. Two phases of a flow-advected texture cross-faded so neither stretches. | Gust-lattice reorientation (`WindAdvection`) |

## Seasons, snow & ambient life

Design: [`docs/design/cozy-builder.md` §4.14](../design/cozy-builder.md#414-seasons-r25) (R25) and §5.16 (G16.10).

| | Reading | In quat-3d |
|---|---|---|
| 🗺 | **Real-time Rendering of Accumulated Snow** — Ohlsson & Seipel, SIGRAD 2004. Exposure from a top-down depth map plus slope-based coverage. [PDF](https://ep.liu.se/ecp/013/007/ecp01307.pdf) | R25.3 precipitation occlusion map and snow coverage |
| 🗺 | **Real-time accumulation of occlusion-based snow** — Reynolds, Laycock & Day, The Visual Computer 2015. [DOI](https://doi.org/10.1007/s00371-014-0995-5) | R25.3 |
| 🗺 | **Computer Modelling of Fallen Snow** — Fearing, SIGGRAPH 2000 (offline accumulation and stability; the physical reference). [SIGGRAPH history](https://history.siggraph.org/?p=118252) | R25.3 coverage rules |
| 🗺 | **Real-Time Rendering of Seasonal Influenced Trees** — Braitmaier, Diepstraten & Ertl, Theory and Practice of Computer Graphics 2004 (leaf pigments in shaders). | R25.2 `SeasonalFoliage` colour ramp (four per-season tint keys today; a pigment model is a possible refinement) |
| 🗺 | **Realistic Simulation of Seasonal Variant Maples** — Zhou, Dong & Mei (chlorophyll / carotenoid / anthocyanin over time). [HAL](https://hal.archives-ouvertes.fr/inria-00521833) | R25.2 ramp authoring |
| 🗺 | **Flocks, Herds, and Schools: A Distributed Behavioral Model** — Reynolds, SIGGRAPH 1987 (boids). [DOI](https://doi.org/10.1145/37401.37406) | G16.9 birds |

## Input

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Input System: Actions, Interactions and Processors** — Unity Technologies, Input System package manual. [docs.unity3d.com](https://docs.unity3d.com/Packages/com.unity.inputsystem@1.11/manual/Actions.html) | G5.1 action / binding / trigger / modifier model (`include/engine/input/action_map.hpp`) |
| ✅ | **Enhanced Input** — Epic Games, Unreal Engine documentation (input mapping contexts with priority and consumption, chorded actions). [dev.epicgames.com](https://dev.epicgames.com/documentation/en-us/unreal-engine/enhanced-input-in-unreal-engine) | G5.1 context stack and chords (`src/input/actions.cpp`) |

## Cameras, tools & game architecture

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Critically Damped Ease-In/Ease-Out Smoothing** — Lowe, Game Programming Gems 4 (2004). See also Holden's *Spring-It-On* under Animation. | `include/engine/core/spring.hpp`; G15.1 camera rig smoothing (`src/scene/camera_rig_system.cpp`) |
| ✅ | **50 Game Camera Mistakes** — Nesky, GDC 2014. [GDC Vault](https://www.gdcvault.com/play/1020460/50-Camera) | G15.1 pitch eased with zoom (`src/scene/camera_rig.cpp`); G15.2 follow-rig occlusion: pull in at once, ease out (`src/scene/follow_rig.cpp`) |
| ✅ | **Real-Time Cameras** — Haigh-Hutchinson, Morgan Kaufmann 2009. | G15.1 target-space orbit rig (`include/engine/scene/camera_rig.hpp`); G15.2 third-person follow rig and its sphere-cast collision (ch. 7, `src/scene/follow_rig.cpp`) |
| 🔧 | **Semantic Versioning 2.0.0** — Preston-Werner. [semver.org](https://semver.org/spec/v2.0.0.html) | P8 SDK versioning policy (`docs/sdk.md`, `cmake/Quat3dInstall.cmake`) |
| 🔧 | **CMake: Importing and Exporting Guide** — Kitware (exported targets, package config and version files). [cmake.org](https://cmake.org/cmake/help/latest/guide/importing-exporting/index.html) | P8 `find_package(quat3d CONFIG)` (`cmake/Quat3dInstall.cmake`, `cmake/quat3dConfig.cmake.in`) |
| 🗺 | **Game Programming Patterns: Command** — Nystrom, 2014. [online](https://gameprogrammingpatterns.com/command.html) · and **Design Patterns** — Gamma, Helm, Johnson, Vlissides, 1994 (Command, Memento). | E1 `core::CommandStack`; G16.6 undo/redo |

## Animation, physics & navigation

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Spring-It-On: The Game Developer's Spring-Roll-Call** — Holden, 2021 (critically damped springs). [theorangeduck.com](https://www.theorangeduck.com/page/spring-roll-call) | `include/engine/core/spring.hpp` (foot placement, the G15.1 camera rig) |
| 🗺 | **FABRIK: A fast, iterative solver for the Inverse Kinematics problem** — Aristidou & Lasenby, Graphical Models 2011. [project page](https://www.andreasaristidou.com/FABRIK) | Multi-bone IK chains (today: analytic two-bone IK in `include/engine/animation/two_bone_ik.hpp`) |
| 🗺 | **Motion Matching and The Road to Next-Gen Animation** — Clavet, GDC 2016. [GDC Vault](https://www.gdcvault.com/play/1022985/Motion-Matching-and-The-Road) | Animation track |
| 🗺 | **Learned Motion Matching** — Holden, Kanoun, Perepichka, Popa, SIGGRAPH 2020. [theorangeduck.com](https://www.theorangeduck.com/page/learned-motion-matching) | Animation track |
| 🗺 | **XPBD: Position-Based Simulation of Compliant Constrained Dynamics** — Macklin, Müller, Chentanez, MIG 2016. [PDF](https://matthias-research.github.io/pages/publications/XPBD.pdf) | Cloth (G-track) |
| ✅ | **Jolt Physics** documentation — Rouwé. [jrouwe.github.io/JoltPhysics](https://jrouwe.github.io/JoltPhysics/) | `src/physics/` |
| ✅ | **Recast & Detour** — Mononen. [GitHub](https://github.com/recastnavigation/recastnavigation) | Navigation meshes and pathfinding |
| 🔧 | **Optimized Spatial Hashing for Collision Detection of Deformable Objects** — Teschner, Heidelberger, Müller, Pomeranets, Gross, VMV 2003. A uniform grid hashed into a fixed-size table, for neighbour queries without a grid the size of the world. [PDF](https://cgweb.informatik.uni-freiburg.de/publications/2003_VMV_collisionDetectionHashing.pdf) | Nav agent separation neighbours, `src/scene/nav_separation.cpp` (#94) |
| 🔧 | **Particle Simulation using CUDA** — Green (NVIDIA), 2010. Sort particles by cell hash and keep a cell-start table, instead of per-cell lists. [PDF](https://developer.download.nvidia.com/assets/cuda/files/particles.pdf) | The same grid's flat layout, built with a counting sort (#94) |
| 🔧 | **The Art of Computer Programming, Vol. 3: Sorting and Searching**, §6.4 (multiplicative "Fibonacci" hashing) — Knuth, 2nd ed., 1998. [book page](https://www-cs-faculty.stanford.edu/~knuth/taocp.html) | Cell-key hash in `src/scene/nav_separation.cpp` (#94) |

## RTS: simulation, movement, fog of war and crowds

Design: [`docs/design/rts.md`](../design/rts.md) (ROADMAP G21, A14.4).

| | Reading | In quat-3d |
|---|---|---|
| 🗺 | **1500 Archers on a 28.8: Network Programming in Age of Empires and Beyond** — Bettner & Terrano, GDC 2001. Deterministic command lockstep with scheduled turns, adaptive turn length, out-of-sync detection by checksums; 250 ms of command latency is unnoticeable in RTS play. [Game Developer](https://www.gamedeveloper.com/programming/1500-archers-on-a-28-8-network-programming-in-age-of-empires-and-beyond) | G21.6 lockstep, G21.0 command stream and state hash (`rts.md` §9) |
| 🗺 | **Floating Point Determinism** (2010) and **Deterministic Lockstep** (2014) — Fiedler (Gaffer On Games). Why float results differ across compilers and hardware; lockstep input delay. [floating point](https://gafferongames.com/post/floating_point_determinism/) · [lockstep](https://gafferongames.com/post/deterministic_lockstep/) | G21.0 fixed-point sim (`rts.md` §4.3) |
| 🗺 | **s2client-proto** — Blizzard. StarCraft II's game loop: 16 loops per game second, 22.4 per real second at "Faster". [GitHub](https://github.com/Blizzard/s2client-proto) | The 20 Hz sim tick (`rts.md` §4.1) |
| 🗺 | **Crowd Pathfinding and Steering Using Flow Field Tiles** — Emerson, *Game AI Pro*, ch. 23, 2013 (Supreme Commander 2). Sectors, portals, a portal-graph A\* and flow fields over the corridor. [gameaipro.com](https://www.gameaipro.com/) | G21.2a flow fields (`rts.md` §6.2–6.3) |
| 🗺 | **Reciprocal n-Body Collision Avoidance** — van den Berg, Guy, Lin & Manocha, ISRR 2009 (Springer STAR 70, 2011); the **RVO2 Library**. ORCA half-planes and the 2D linear program. [RVO2](https://gamma.cs.unc.edu/RVO2/) | G21.2b fixed-point ORCA (`rts.md` §6.5) |
| 🗺 | **Reciprocal Velocity Obstacles for Real-Time Multi-Agent Navigation** — van den Berg, Lin & Manocha, ICRA 2008. ORCA's predecessor. [project page](https://gamma.cs.unc.edu/RVO/) | Background for G21.2b |
| 🗺 | **ClearPath: Highly Parallel Collision Avoidance for Multi-Agent Simulation** — Guy, Chhugani, Kim, Satish, Lin, Manocha & Dubey, SCA 2009. Velocity-obstacle avoidance on data-parallel hardware. [project page](https://gamma.cs.unc.edu/CA/) | G21.2c GPU avoidance |
| 🗺 | **Continuum Crowds** — Treuille, Cooper & Popović, SIGGRAPH 2006. Crowds as a density field with a per-group dynamic potential (considered, not chosen). [PDF](https://grail.cs.washington.edu/projects/crowd-flows/continuum-crowds.pdf) | Alternative in `rts.md` §6.5 |
| 🗺 | **A Fast Iterative Method for Eikonal Equations** — Jeong & Whitaker, SIAM J. Sci. Comput. 30(5), 2008; and **A Fast Marching Level Set Method for Monotonically Advancing Fronts** — Sethian, PNAS 93(4), 1996. Continuous eikonal solvers (considered; the engine uses exact integer shortest paths instead). | Alternative in `rts.md` §6.3 |
| 🗺 | **Shortest-path forest with topological ordering** — Dial, CACM 12(11), 1969. Dijkstra with bucket queues for small integer weights. | G21.2a CPU integration field |
| 🗺 | **Coordinated Unit Movement** and **Implementing Coordinated Movement** — Pottinger (Ensemble Studios), Game Developer, 1999. Formations and group movement in Age of Empires II. [Game Developer](https://www.gamedeveloper.com/programming/coordinated-unit-movement) | G21.1a formations (`rts.md` §5.3) |
| 🗺 | **Steering Behaviors For Autonomous Characters** — Reynolds, GDC 1999. Seek, arrive, separation. [red3d.com](https://www.red3d.com/cwr/steer/) | G21.2b steering (`rts.md` §6.4) |
| 🗺 | **A Story of Fog and War** — Riot Games technology blog. A gameplay visibility grid rendered through upsampling, blur and a temporal fade. [technology.riotgames.com](https://technology.riotgames.com/news/story-fog-and-war) | G21.3b fog rendering (`rts.md` §7.3) |
| 🗺 | **Animated Crowd Rendering** — Dudash, *GPU Gems 3*, ch. 2, 2007. Instanced crowds with animation baked into textures (considered; the engine uses compute-skinned shared poses). [NVIDIA](https://developer.nvidia.com/gpugems/gpugems3/part-i-geometry/chapter-2-animated-crowd-rendering) | Alternative in `rts.md` §8.1 |
| 🗺 | **PCG: A Family of Simple Fast Space-Efficient Statistically Good Algorithms for Random Number Generation** — O'Neill, 2014. [pcg-random.org](https://www.pcg-random.org/) | G21.0 sim RNG |

## Networking

| | Reading | In quat-3d |
|---|---|---|
| ✅ | **Fix Your Timestep!** — Fiedler (Gaffer On Games), 2004. Fixed-step simulation with an accumulator. [gafferongames.com](https://gafferongames.com/post/fix_your_timestep/) | Jolt steps on a fixed 1/120 s accumulator (`src/physics/physics_world.cpp`); `src/core/sim_clock.cpp` drops hitches over 0.25 s and slices long frames into physics-budget steps |
| ✅ | **Networking for Game Programmers** and **Networked Physics** (series) — Fiedler. UDP, reliability, snapshot interpolation, state sync. [gafferongames.com](https://gafferongames.com/) · [Networked Physics](https://gafferongames.com/categories/networked-physics/) | Snapshots in `src/net/replication.cpp` (clients smooth exponentially toward the latest snapshot rather than buffering and interpolating between two); UDP and reliability come from GameNetworkingSockets (`src/net/transport.cpp`) |
| ✅ | **Fast-Paced Multiplayer** (series) — Gambetta. Client prediction, server reconciliation, entity interpolation, lag compensation. [gabrielgambetta.com](https://www.gabrielgambetta.com/client-server-game-architecture.html) | Prediction + reconciliation: `src/net/prediction.cpp`, `character_step.cpp` (no lag compensation yet) |
| ✅ | **Latency Compensating Methods in Client/Server In-game Protocol Design and Optimization** — Bernier (Valve), GDC 2001; and **Source Multiplayer Networking**. [Bernier](https://developer.valvesoftware.com/wiki/Latency_Compensating_Methods_in_Client/Server_In-game_Protocol_Design_and_Optimization) · [Source networking](https://developer.valvesoftware.com/wiki/Source_Multiplayer_Networking) | Client prediction in `src/net/prediction.cpp`; server-side lag compensation not implemented |
| 🗺 | **Overwatch Gameplay Architecture and Netcode** — Timothy Ford (Blizzard), GDC 2017. ECS plus deterministic prediction and rollback. [GDC Vault](https://www.gdcvault.com/play/1024001/-Overwatch-Gameplay-Architecture-and) | Net + ECS design |
| 🗺 | **I Shot You First: Networking the Gameplay of Halo: Reach** — Aldridge (Bungie), GDC 2011. [GDC Vault](https://www.gdcvault.com/play/1014346/I-Shot-You-First-Networking) · [video (GDC YouTube)](https://www.youtube.com/watch?v=h47zZrqjgLc) | Replication priorities |
| 🗺 | **8 Frames in 16ms: Rollback Networking in Mortal Kombat and Injustice 2** — Stallone (NetherRealm), GDC 2018. [GDC Vault](https://www.gdcvault.com/play/1025471/8-Frames-in-16ms-Rollback) | Rollback (A10.4 checkpoints) |
| ✅ | **Quake 3 Source Code Review: Network Model** — Sanglard, 2012. Delta-compressed snapshots, in readable form. [fabiensanglard.net](https://fabiensanglard.net/quake3/network.php) | `src/net/replication.cpp` sends only entities that moved since the last snapshot plus periodic reliable keyframes: simpler than Quake 3's per-client delta against the last acknowledged snapshot |

## Water

| | Reading | In quat-3d |
|---|---|---|
| 🔧 | **Simulating Ocean Water** — Tessendorf, SIGGRAPH course notes, 2001 (FFT oceans; 2004 revision linked). [PDF](https://jtessen.people.clemson.edu/reports/papers_files/coursenotes2004.pdf) | R16.1: time evolution (eq. 26), choppy displacement (eq. 29, Gerstner-signed), frequency quantisation to a repeat period, Jacobian foam: `src/water/ocean_reference.cpp` (CPU reference), `assets/shaders/ocean_fft.slang` (GPU) |
| 🔧 | **Empirical Directional Wave Spectra for Computer Graphics** — Horvath, DigiPro 2015. | R16.1: JONSWAP with fetch-limited alpha and peak (eqs. 28–29), TMA depth attenuation (eq. 30), Hasselmann spreading with the swell term (eqs. 43, 45): `src/water/ocean_spectrum.cpp`, mirrored in `assets/shaders/lib/ocean_spectrum.slang` |
| 🔧 | **Measurements of Wind-Wave Growth and Swell Decay during the Joint North Sea Wave Project (JONSWAP)** — Hasselmann et al., 1973; **Directional Wave Spectra Observed during JONSWAP 1973** — Hasselmann, Dunckel & Ewing, 1980. | The spectrum's shape and spreading exponents (via Horvath) |
| 🔧 | **A Proposed Spectral Form for Fully Developed Wind Seas** — Pierson & Moskowitz, J. Geophys. Res. 69(24), 1964. | The fetch cap: a sea stops growing at w_p U / g = 0.855 (`ocean_spectrum.cpp`) |
| 🔧 | **Continuous Distance-Dependent Level of Detail for Rendering Heightmaps (CDLOD)** — Strugar, JGT 14(4), 2009 (see Terrain). | R16.1: the ocean surface mesh, camera-centred nested grids anchored in world space over the sea plane, morphed by distance (no cracks, no swimming): `include/engine/renderer/ocean_lod.hpp`, `ocean_surface.slang` |
| 🔧 | **High Performance Discrete Fourier Transforms on Graphics Processors** — Govindaraju, Lloyd, Dotsenko, Smith & Manferdelli, SC08. | R16.1: the radix-2 Stockham inverse FFT in shared memory, `assets/shaders/ocean_fft.slang` |
| 🔧 | **LEAN Mapping** — Olano & Baker, I3D 2010; **Real-time Realistic Ocean Lighting using Seamless Transitions from Geometry to BRDF** — Bruneton, Neyret & Holzschuch, Eurographics 2010. | R16.1: squared slopes mip-mapped next to the slopes, so distant water turns the filtered-away wave slopes into GGX roughness (`ocean_assemble.slang`, `ocean_surface.slang`) |
| 🔧 | **Rendering Natural Waters** — Premoze & Ashikhmin, Computer Graphics Forum 20(4), 2001. | R16.1: Beer-Lambert absorption and closed-form single scattering of the refracted sun and sky in the water column (`ocean_surface.slang`) |
| 🔧 | **Wakes, Explosions and Lighting: Interactive Water Simulation in Atlas** — Mihelich & Tcheblokov, GDC 2019. | R16.1: light through thin crests toward a viewer facing the sun, persistent decaying Jacobian foam (`ocean_surface.slang`, `ocean_assemble.slang`) |
