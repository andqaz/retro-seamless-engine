# Surface and Form

## Surface — texture processing

The OpenGL material path checks the target, format and mip chain before processing eligible repeating RGBA8 textures. It preserves the object identity and normalized texture coordinates, allowing later draws to use the prepared result. The cache is scoped to GPU resources. An upload can invalidate a previous result. Skipping unsuitable textures avoids treating every interface image or render target as a wall.

RSE includes separate learned weight sets for world and character textures. The shader representation packs four responses per vector and subtracts the network’s response to a zero input from the output bias. These are local reconstruction filters. They cannot retrieve a missing label from a blurred texture or guarantee a particular face. The presence of a weight file in the repository does not mean every renderer executes that model.

## RSE Contour in Half-Life

[Watch the demonstration](https://youtu.be/E27AxPMgCiI?t=89) · [Compare four pairs of captures](https://andqaz.github.io/retro-seamless-engine/#contour)

Use Studio OpenGL, set geometry above zero and disable split view before launch. The split path skips reconstruction so that both halves can share a scene. The optional Valve HD pack comes from the installed game.

### Choosing where to add detail

Contour evaluates 11 local features with a 24-unit hidden layer. They describe edge length, alignment, neighboring planes and how smoothly the adjacent faces meet. Training uses labeled regions from classic and Valve HD models. The runtime classifier uses local geometry, so it can score an edge without knowing the name of the character. The score is one input to the decision. Geometric constraints can still reject a change near a crease or flat surface.

The Studio client builds a render mesh in memory and reuses it across frames. For edges spanning bones, the current pose limits the offset near a fold. The original skeleton drives the result. Unsupported layouts and meshes that exceed the cache budget keep their original geometry. The green wireframe in the video is a diagnostic view.

### Pipes and moving mechanisms

A separate BSP pass checks connected strips of faces for consistent curvature. For moving brushes it uses the interpolated entity pose. This changes the rendered surface while the original level collision stays in place. The pass can skip short or ambiguous intersections.

The adapter stores its own configuration and runtime files. These passes do not overwrite the original Half-Life BSP maps, MDL models or texture data. The working-copy tools described below serve other preparation paths.

[Classifier](https://github.com/andqaz/retro-seamless-engine/blob/main/compat/goldsrc/contour.hpp) · [Mesh cache](https://github.com/andqaz/retro-seamless-engine/blob/main/compat/goldsrc/arc_cache.hpp) · [BSP pass](https://github.com/andqaz/retro-seamless-engine/blob/main/compat/goldsrc/brush_pass.hpp)


## Form — pre-launch geometry

The geometry processor inspects supported assets in a working copy. It can adjust an existing surface or subdivide eligible triangles. Balanced keeps the triangle count. High allows a limited increase. Ultra is constrained by the format. Dense can split compatible MDL and OGF triangles into up to four faces. KFS and W3D retain topology. Check the preparation report for skipped or unresolved assets.

A subdivided flat triangle is still flat unless the added vertices move. Examine the silhouette from several angles, texture seams at joints, fingers during animation and the shape of a weapon during reload. If a joint separates, turn off geometry for that game. Saved games may be separate in a prepared copy.

The original Half-Life lighting gallery holds geometry constant. See the Contour comparisons above for mesh reconstruction.

[Texture eligibility](../../compat/enhance/material_gl.cpp) · [Network packing](../../compat/enhance/material_network.hpp) · [Mesh operations](../../compat/launcher/model_tessellation.cpp)
