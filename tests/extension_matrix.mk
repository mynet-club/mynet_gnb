# Reuse the actual product objects, replacing only the CLI entry point.
matrix_probe: tests/test_extension_matrix.c matrix_cli.o $(GNB_CORE_OBJS) $(GNB_PF_OBJS) $(CRYPTO_OBJS) $(ZLIB_OBJS) $(filter-out ./src/cli/gnb.o src/cli/gnb.o,$(GNB_OBJS))
	$(CC) $(GNB_CFLAGS) -UNDEBUG -o $@ $^ $(GNB_LDFLAGS) -pthread

matrix_cli.o: src/cli/gnb.c $(MYNET_FEATURES)
	$(CC) $(GNB_CFLAGS) -Dmain=gnb_cli_main -c -o $@ $<
