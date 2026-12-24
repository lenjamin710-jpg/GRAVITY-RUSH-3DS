Kat character asset notes for GravityRush3DS
=============================================

The current Nintendo 3DS renderer in source/main.c draws geometry directly
into a software framebuffer. It does not currently load PNG textures or
sprite sheets. Therefore expression PNGs must not be referenced by the
runtime until a PNG decoder / texture upload path is implemented.

Design constraints:
- Preserve the existing Kat design. Do not alter face, eyes, hair, outfit,
  proportions, or recognizable details.
- Use expression references for dialogue portrait planning only.
- Use pose/costume references for mesh and rig review.
- Improve animation and rigging without redesigning Kat.
- Dusty can be improved independently.

Asset package prepared from the three user-supplied reference sheets:
GravityRush_Kat_PNG_y_Base_Modelo.zip

Package contents:
- 11 individual PNG expression crops (reference crops; pale background remains).
- 3 full reference sheets in PNG format.
- README with model/animation checklist.

Integration status:
- The package is prepared for download, but the binary PNG files are not
  committed in this repository yet.
- The current game runtime does not display these PNG portraits.
- Next technical step: add a supported PNG loading path, then add portrait
  placement/rendering on the dialogue screen and verify on actual 2DS hardware.

No 3D model file (OBJ/FBX/DAE) was included in the supplied references, so this
folder does not claim to contain a replacement or upgraded Kat mesh.
