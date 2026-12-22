        /* Where the busy code sits (docs/06, "Where the code sits matters"). Goes at the start of the
         * program, inside the SDK's own linker script: see the Makefile.
         *
         * The processor's instruction cache is 16 KB and each address has one place in it. So the
         * cache is shared out by hand: the small functions that everybody calls live up to 0x1800
         * and nothing busy is ever put on top of them; the rest, up to 0x4400 (where the next turn
         * begins), is for whoever is at work: the scenery, then the objects, then the commands.
         * Those take turns, so they can share. What fills the gaps runs at other times.
         * (Positions here count from the start of the section, 0x400: 0x1400 is 0x1800 in the cache.)
         * A name that no longer exists is ignored without a word: tools/n64layout.py looks. */
        . = ALIGN(32);
        *(.text.block_slow)
        *recomp.o(.text.recomp_call)
        *(.text.gte_point .text.gte_fog3 .text.op_mult .text.interp_tick .text.hw_tick)
        *(.text.interp_wait_turns .text.interp_wait_turns.part.0)
        *(.text.block_enter .text.interp_attend .text.disable_interrupts .text.enable_interrupts)
        *rt_gpu.o(.text.gpu_packet)
        *draw.o(.text.polygon .text.paint)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_world.o(.text.hand_over .text.look_up .text.native_world)
        *draw.o(.text.scene_still .text.scene_draw)
        *rt_gpu.o(.text.gpu_scene)
        *rt_spu.o(.text.run .text.ramp .text.flush .text.control .text.step)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_objects.o(.text.corner .text.next_corner .text.take .text.texture .text.color .text.native_objects .text.sil_draw)
        *draw.o(.text.draw_prepare) /* the objects' most of all: never on top of them */
        *rt_hw.o(.text.hw_write)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_gpu.o(.text.execute .text.command_length)
        *draw.o(.text.draw_prepared .text.draw_command .text.same_light .text.use .text.set_mode .text.tile_for)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_interp.o(.text.interp_run)
        *rt_hw.o(.text.hw_read)
        *(.text.near_r32 .text.near_w32 .text.near_r16 .text.near_w16 .text.near_r8 .text.near_w8) /* for the functions that use the hardware */
        guest_code = .; /* translated code from here on (gte_project makes no difference): guest_vector, n64/mem.S */
        *recomp_p*.o(.text.f_80043310) /* USA; the busiest translated function: left to chance it fell on block_enter, 6% slower */
        *(.text.gte_project)
        *recomp.o(.text .text.*)
        *recomp_p*.o(.text .text.*)
        *recomp_module.o(.text .text.*)
        *test_memory.o(.text .text.*)
        guest_code_words = ABSOLUTE((. - guest_code) / 4);
