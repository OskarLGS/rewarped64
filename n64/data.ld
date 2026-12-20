        /* The data everybody uses, side by side (docs/06, "Where the data sits matters"). The data cache is
         * 8 KB and, like the other one, each address has one place in it: these must not share any.
         * They follow the small variables, which start on a multiple of 8 KB (see the Makefile); all
         * together they leave the cache's last part for the stack. tools/n64layout.py checks it. */
        *(.bss.cpu .bss.scratch .bss.voice .bss.sum.* .bss.reg)
