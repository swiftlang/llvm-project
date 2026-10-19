//==--- DiagnosticInteropKinds.td - libInterop diagnostics ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// Diagnostics of the Swift/C++ interoperability analyses.
//===----------------------------------------------------------------------===//

let Component = "Interop" in {

def warn_interop_annotation_mismatch : Warning<
  "type '%0' has annotation '%1' but inferred as '%2'">,
  InGroup<InteropAnnotationMismatch>, DefaultIgnore;

def warn_interop_suggest_self_contained : Warning<
  "type '%0' was inferred as 'self-contained'">,
  InGroup<InteropSuggestSelfContained>, DefaultIgnore;

def warn_interop_suggest_view : Warning<
  "type '%0' was inferred as 'view'">,
  InGroup<InteropSuggestView>, DefaultIgnore;

def warn_interop_suggest_trivially_self_contained : Warning<
  "type '%0' was trivially inferred as 'self-contained'">,
  InGroup<InteropSuggestTriviallySelfContained>;


def note_interop_holds_reference_field : Note<
  "holds reference field '%0'">;
def note_interop_holds_raw_pointer_field : Note<
  "holds unmanaged raw-pointer field '%0'">;
def note_interop_holds_field_that_was_a_view : Note<
  "holds field '%0' that was %select{annotated|inferred}1 as 'view'">;
def note_interop_derives_from_class_that_was_a_view : Note<
  "derives from class '%0' that was %select{annotated|inferred}1 as 'view'">;

}
