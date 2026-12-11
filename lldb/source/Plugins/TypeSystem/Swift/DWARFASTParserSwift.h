//===-- DWARFASTParserSwift.h -----------------------------------*- C++ -*-===//
//
// This source file is part of the Swift.org open source project
//
// Copyright (c) 2014 - 2016 Apple Inc. and the Swift project authors
// Licensed under Apache License v2.0 with Runtime Library Exception
//
// See https://swift.org/LICENSE.txt for license information
// See https://swift.org/CONTRIBUTORS.txt for the list of Swift project authors
//
//===----------------------------------------------------------------------===//

#ifndef liblldb_DWARFASTParserSwift_h_
#define liblldb_DWARFASTParserSwift_h_

#include "Plugins/SymbolFile/DWARF/DWARFASTParser.h"
#include "Plugins/SymbolFile/DWARF/DWARFDIE.h"
#include "swift/RemoteInspection/DescriptorFinder.h"
#include "swift/RemoteInspection/TypeRef.h"
#include "llvm/ADT/StringRef.h"

namespace swift {
namespace reflection {
class TypeInfo;
} // namespace reflection
namespace remote {
struct TypeInfoProvider;
} // namespace remote
} // namespace swift

namespace lldb_private { class TypeSystemSwiftTypeRef; }

class DWARFASTParserSwift
    : public llvm::RTTIExtends<DWARFASTParserSwift,
                               lldb_private::plugin::dwarf::DWARFASTParser>,
      public swift::reflection::DescriptorFinder {
public:
  using DWARFDIE = lldb_private::plugin::dwarf::DWARFDIE;
  DWARFASTParserSwift(lldb_private::TypeSystemSwiftTypeRef &swift_typesystem);

  virtual ~DWARFASTParserSwift();

  /// Returns a new parser for \p type_system if it is a Swift type system.
  /// SwiftASTContext parses DWARF with its TypeSystemSwiftTypeRef.
  static std::unique_ptr<DWARFASTParser>
  CreateInstance(lldb_private::TypeSystem &type_system);

  static std::pair<lldb::TypeSP, lldb_private::CompilerType>
  ResolveTypeAlias(lldb_private::CompilerType alias);
  lldb::TypeSP ParseTypeFromDWARF(const lldb_private::SymbolContext &sc,
                                  const DWARFDIE &die,
                                  bool *type_is_new_ptr) override;

  lldb_private::ConstString
  ConstructDemangledNameFromDWARF(const DWARFDIE &die) override;

  lldb_private::Function *
  ParseFunctionFromDWARF(lldb_private::CompileUnit &comp_unit,
                         const DWARFDIE &die,
                         lldb_private::AddressRanges ranges) override;

  bool CompleteTypeFromDWARF(
      const DWARFDIE &die, lldb_private::Type *type,
      const lldb_private::CompilerType &compiler_type) override {
    return false;
  }

  lldb_private::CompilerDecl
  GetDeclForUIDFromDWARF(const DWARFDIE &die) override {
    return lldb_private::CompilerDecl();
  }

  lldb_private::CompilerDeclContext
  GetDeclContextForUIDFromDWARF(const DWARFDIE &die) override;

  lldb_private::CompilerDeclContext
  GetDeclContextContainingUIDFromDWARF(const DWARFDIE &die) override;

  void EnsureAllDIEsInDeclContextHaveBeenParsed(
      lldb_private::CompilerDeclContext decl_context) override {}

  // FIXME: What should this do?
  std::string GetDIEClassTemplateParams(DWARFDIE die) override {
    assert(false && "DWARFASTParserSwift::GetDIEClassTemplateParams has not "
                    "yet been implemented");
    return {};
  }

  // LLVM RTTI support
  static char ID;

  /// Returns the value of the boolean `swift.*` DW_TAG_LLVM_annotation named
  /// \p annotation_name on \p die, or false if the DIE carries no such
  /// annotation.
  static bool HasSwiftFlagAnnotation(const DWARFDIE &die,
                                     llvm::StringRef annotation_name);

  /// Returns a field descriptor constructed from DWARF info.
  std::unique_ptr<swift::reflection::FieldDescriptorBase>
  getFieldDescriptor(const swift::reflection::TypeRef *TR,
                     swift::Mangle::ManglingFlavor flavor) override;

  /// Returns a builtin descriptor constructed from DWARF info.
  std::unique_ptr<swift::reflection::BuiltinTypeDescriptorBase>
  getBuiltinTypeDescriptor(const swift::reflection::TypeRef *TR,
                           swift::Mangle::ManglingFlavor flavor) override;

private:
  /// Returns the canonical demangle tree of a die's type.
  NodePointer GetCanonicalDemangleTree(DWARFDIE &die);

protected:
  lldb_private::TypeSystemSwiftTypeRef &m_swift_typesystem;
  swift::Demangle::Demangler m_dem;
};

#endif // liblldb_DWARFASTParserSwift_h_
