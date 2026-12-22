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
        *(.text.gte_point .text.gte_fog3 .text.gte_nclip .text.gte_average3 .text.op_mult .text.interp_tick)
        *(.text.interp_wait_turns .text.interp_wait_turns.part.0)
        *(.text.block_enter .text.interp_attend .text.disable_interrupts .text.enable_interrupts)
        *rt_gpu.o(.text.gpu_packet)
        *draw.o(.text.paint)
        *recomp.o(.text.recomp_goto)
        *(.text.gte_multiply)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* choosing the scenery's polygons */
        *rt_world.o(.text.hand_over .text.new_place .text.record .text.native_world)
        *(.text.gte_sides)
        *draw.o(.text.scene_still .text.scene_make)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* the sound; behind it, what draws the hero's shadow, called by execute (below), which has the same places as the first of these */
        *rt_spu.o(.text.run .text.ramp .text.flush .text.control .text.step)
        *rt_gpu.o(.text.polygon .text.flat_one .text.fill)
        *draw.o(.text.convert)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_objects.o(.text.corner .text.next_corner .text.take .text.texture .text.color .text.model_corner .text.put_command .text.native_objects)
        *draw.o(.text.draw_prepare) /* the objects' most of all: never on top of them */
        *rt_hw.o(.text.hw_write)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* sending the picture */
        *rt_gpu.o(.text.execute .text.command_length .text.gpu_scene)
        *rt_hw.o(.text.draw_list)
        *draw.o(.text.command .text.draw_command .text.run_add .text.send_run .text.same_light .text.tile_for .text.scene_draw)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_interp.o(.text.interp_run)
        *rt_hw.o(.text.hw_read)
        *(.text.near_r32 .text.near_w32 .text.near_r16 .text.near_w16 .text.near_r8 .text.near_w8) /* for the functions that use the hardware */
        guest_code = .; /* translated code from here on (gte_project makes no difference): guest_vector, n64/mem.S */
        *recomp_p*.o(.text.f_80043310) /* USA; the busiest translated function: left to chance it fell on block_enter, 6% slower */
        *rt_n_first_object.o(.text .text.*) /* the first game (empty in the third): it calls the next one for every corner, and once fell on it */
        *(.text.gte_project)
        *recomp.o(.text .text.*)
        *recomp_p*.o(.text .text.*)
        *recomp_module.o(.text .text.*)
        *test_memory.o(.text .text.*)
        guest_code_words = ABSOLUTE((. - guest_code) / 4);
