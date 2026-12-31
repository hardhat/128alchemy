; Export the symbols for: CarPallette, CarTiles, CloudsPalette, CloudsTiles, RoadPalette, RoadTiles, TitlePalette, TitleTiles

  .module img
  .optsdcc -mz80

	.globl _gfx_palette
    .globl _gfx_palette_len
	.globl _gfx_tiles_aa
    .globl _gfx_tiles_aa_data
    .globl _gfx_tiles_aa_len
    .globl _gfx_tiles_ab
    .globl _gfx_tiles_ab_data
    .globl _gfx_tiles_ab_len
    .globl _gfx_tiles_ac
    .globl _gfx_tiles_ac_data
    .globl _gfx_tiles_ac_len
    .globl _gfx_tiles_ad
    .globl _gfx_tiles_ad_data
    .globl _gfx_tiles_ad_len
    .globl _decompress_tiles
    .globl dzx0_standard

    .area _DATA
_os:
    .ds 1

    .area _TEXT

_gfx_palette:
    .incbin "img/spritesheet.ztp"
_gfx_palette_len:
    .dw .-_gfx_palette
_gfx_tiles_aa:
    .dw _gfx_tiles_aa_data
_gfx_tiles_aa_data:
    .incbin "img/gfx_aa.zx0"
_gfx_tiles_aa_len:
    .dw .-_gfx_tiles_aa_data
_gfx_tiles_ab:
    .dw _gfx_tiles_ab_data
_gfx_tiles_ab_data:
    .incbin "img/gfx_ab.zx0"
_gfx_tiles_ab_len:
    .dw .-_gfx_tiles_ab_data
_gfx_tiles_ac:
    .dw _gfx_tiles_ac_data
_gfx_tiles_ac_data:
    .incbin "img/gfx_ac.zx0"
_gfx_tiles_ac_len:
    .dw .-_gfx_tiles_ac_data
_gfx_tiles_ad:
    .dw _gfx_tiles_ad_data
_gfx_tiles_ad_data:
    .incbin "img/gfx_ad.zx0"
_gfx_tiles_ad_len:
    .dw .-_gfx_tiles_ad_data

  .area _TEXT

_decompress_tiles:
    IN A,(#0xF0)
    LD (_os),A
    DI
    LD A,#0x44
    OUT (#0xF0),A
    LD HL,#_gfx_tiles_aa_data
    LD DE,#0
    CALL dzx0_standard
    LD A,#0x45
    OUT (#0xF0),A
    LD HL,#_gfx_tiles_ab_data
    LD DE,#0
    CALL dzx0_standard
    LD A,#0x46
    OUT (#0xF0),A
    LD HL,#_gfx_tiles_ac_data
    LD DE,#0
    CALL dzx0_standard
    LD A,#0x47
    OUT (#0xF0),A
    LD HL,#_gfx_tiles_ad_data
    LD DE,#0
    CALL dzx0_standard
    LD A,(_os)
    OUT (#0xF0),A
    EI  
    RET
