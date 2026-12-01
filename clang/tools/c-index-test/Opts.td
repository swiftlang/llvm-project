include "llvm/Option/LibraryOptions.td"

def IndexTestCoreOptions : OptionsStruct<"">;

defm : BoolField<"aggregate-json", "false", "Aggregate index data in JSON format">;
defm : ValueField<"cas-path", "StringRef", "", "Path for on-disk CAS/cache.">, MetaVarName<"<path>">;
defm : BoolField<"dependency-file", "false", "module builds should write dependency files">;
defm : RepeatedField<"dependency-target", "StringRef", "module builds should use the given dependency target(s)">, MetaVarName<"<target>">;
defm : BoolField<"dump-imported-module-files", "false", "Print symbols and input files from imported modules">;
defm : RepeatedField<"fcas-plugin-option", "StringRef", "Plugin CAS Options">, MetaVarName<"<name>=<value>">;
defm : ValueField<"fcas-plugin-path", "StringRef", "", "Path for CAS plugin">, MetaVarName<"<path>">;
defm : ValueField<"filepath", "StringRef", "", "File path that can optionally include a line range">, MetaVarName<"<path>[:<start>:<end>]">;
defm : ValueField<"fmodule-format", "StringRef", "\"raw\"", "Container format for clang modules and PCH, 'raw' or 'obj'">, MetaVarName<"<format>">;
defm : BoolField<"gen-deps-reproducer", "false", "Generate a reproducer for the file">;
defm : BoolField<"help", "false", "Display available options">;
defm : BoolField<"ignore-macros", "false", "Skip indexing macros">;
defm : BoolField<"include-locals", "false", "Print local symbols">;
defm : RepeatedField<"index-store-prefix-map", "StringRef", "Remap index store path prefixes">, MetaVarName<"<prefix=replacement>">;
defm : RepeatedField<"invalidated-path", "StringRef", "report the given path as changed since the last scan">, MetaVarName<"<path>">;
defm : BoolField<"materialize-cached-job", "false", "Materialize cached compilation data from upstream CAS">;
defm : ValueField<"module-file", "StringRef", "", "Path to module file to print symbols from">, MetaVarName<"<file>">;
defm : ValueField<"module-name", "StringRef", "", "name of the module, of which we are getting file and module dependencies">, MetaVarName<"<name>">;
defm : ValueField<"o", "StringRef", "", "output file">, MetaVarName<"<file>">;
defm : BoolField<"optimize-cwd", "false", "instruct the scanner to ignore current working directory if safe.">;
defm : ValueField<"output-dir", "StringRef", "", "directory for module output files (defaults 'module-outputs')">, MetaVarName<"<dir>">;
defm : BoolField<"print-record", "false", "Print record info">;
defm : BoolField<"print-source-symbols", "false", "Print symbols from source">;
defm : BoolField<"print-store-format-version", "false", "Print store format version">;
defm : BoolField<"print-unit", "false", "Print unit info">;
defm : BoolField<"prune-cas", "false", "Prune CAS data">;
defm : BoolField<"replay-cached-job", "false", "Replay a cached compilation from the CAS">;
defm : BoolField<"scan-deps", "false", "Get file dependencies">;
defm : BoolField<"scan-deps-by-mod-name", "false", "Get file dependencies by module name alone">;
defm : BoolField<"serialize-diagnostics", "false", "module builds should serialize diagnostics">;
defm : BoolField<"test-cas-cancellation", "false", "perform extra CAS API invocation and cancel it for testing purposes">;
defm : BoolField<"upload-cached-job", "false", "Upload cached compilation data to upstream CAS">;
defm : BoolField<"watch-dir", "false", "Watch directory for file events">;
defm : ValueField<"working-dir", "StringRef", "", "Path for working directory">, MetaVarName<"<dir>">;
