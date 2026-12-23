gps_module(forge.script
           SOURCES script.cc lexer.cc parser.cc printer.cc kinds.cc translate.cc roles.cc
                   words.cc
           DEPS cppliteral forge.codegen forge.spec)
gps_test(forge.script script_test tests/script_test.cc)
