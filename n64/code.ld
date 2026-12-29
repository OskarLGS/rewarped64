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
        *(.text.check_mac0) /* not in every game */

        /* From here on, what one game alone uses is empty in the others (docs/12), so it can come first. */
        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* choosing the scenery's polygons */
        *rt_world.o(.text.first_hand_over .text.first_record) /* not in every game */
        *rt_world.o(.text.new_place .text.record .text.move .text.take_apart)
        *draw.o(.text.scene_still .text.scene_make)
        *(.text.gte_sides)
        *rt_world.o(.text.hand_over)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* the sound, and what is done once for each object */
        *rt_spu.o(.text.run_voice_list .text.finish_chunk .text.sync_voices .text.ramp .text.flush .text.step)
        *rt_objects.o(.text.hand_object)
        *draw.o(.text.convert)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* the objects' triangles */
        *rt_objects.o(.text.corner .text.next_corner .text.take .text.texture .text.color .text.model_corner .text.put_command .text.native_objects .text.unpacked .text.sil_draw)
        *draw.o(.text.draw_prepare) /* the objects' most of all: never on top of them */
        *draw.o(.text.draw_shadow) /* called by execute, below, but not while the rest of that is at work */

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400; /* sending the picture */
        *rt_gpu.o(.text.execute .text.command_length .text.gpu_scene)
        *rt_hw.o(.text.draw_list)
        *draw.o(.text.command .text.draw_command .text.run_add .text.send_run .text.same_light .text.tile_for .text.scene_draw)

        . = ALIGN(. - 0x1400, 0x4000) + 0x1400;
        *rt_n_first_object.o(.text .text.*) /* not in every game: the first game's objects: they call the next one for every corner, and once fell on it */
        *(.text.gte_light) /* not in every game */
        *(.text.gte_project)
        *rt_interp.o(.text.interp_run)
        *rt_hw.o(.text.hw_read)
        *(.text.near_r32 .text.near_w32 .text.near_r16 .text.near_w16 .text.near_r8 .text.near_w8) /* for the functions that use the hardware */
        guest_code = .; /* translated code from here on: guest_vector, n64/mem.S */
        *recomp_p*.o(.text.f_80043310) /* USA; the busiest translated function: left to chance it fell on block_enter, 6% slower */
        *recomp.o(.text .text.*)
        *recomp_p*.o(.text .text.*)
        *recomp_module.o(.text .text.*)
        *test_memory.o(.text .text.*)
        *rt_n_*.o(.text .text.*) /* those nobody was seen in: they too may read where there is nothing */
        guest_code_words = ABSOLUTE((. - guest_code) / 4);
