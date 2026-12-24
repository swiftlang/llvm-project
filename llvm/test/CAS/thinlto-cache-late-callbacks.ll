;; Check that ThinLTO cancels the cache requests through a CAS plugin that are
;; still in flight when it stops waiting for them, and that their callbacks
;; don't use the state that was destroyed by then, which AddressSanitizer
;; reports. The callbacks run on another thread, so the process can exit before
;; a report is complete; check that none starts. The callbacks also must not log
;; after ThinLTO stopped waiting. In-flight requests keep the CAS alive, and the
;; test plugin can't be disposed of from its own threads, so ThinLTO waits for
;; them for a limited time before releasing the CAS, and keeps it alive if they
;; don't complete by then.

; REQUIRES: thread_support, x86-registered-target

; RUN: rm -rf %t && split-file %s %t
; RUN: opt -module-hash -module-summary %t/a.ll -o %t/a.bc
; RUN: opt -module-hash -module-summary %t/b.ll -o %t/b.bc

; DEFINE: %{plugin} = %llvmshlibdir/CASPluginTest%pluginext
; DEFINE: %{populate} = llvm-lto -thinlto-action=run -exported-symbol=a -exported-symbol=b
; DEFINE: %{lto} = %{populate} -thinlto-cache-logging
; DEFINE: %{filecheck} = FileCheck %s --implicit-check-not=AddressSanitizer --implicit-check-not="plugin thread"

; RUN: %{populate} %t/a.bc %t/b.bc \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas1?upstream-path=%t/upstream1:no-logging=1

;; The cache lookups hit, but loading the objects from upstream takes longer
;; than ThinLTO waits, so it cancels the loads.
; RUN: %{lto} %t/a.bc %t/b.bc -thinlto-cache-timeout-ms=400 -thinlto-wait-after-run-ms=1000 \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas2?upstream-path=%t/upstream1:async-load-delay-ms=20000:log-dispose \
; RUN:   2>&1 | %{filecheck} --check-prefix=LOAD --implicit-check-not="LTO cache load"

;; The test plugin logs from its own threads, so its lines can interleave with
;; those of ThinLTO.
; LOAD:     Waiting for outstanding cache requests
; LOAD-DAG: LTO cache lookup
; LOAD-DAG: LTO cache lookup
; LOAD-DAG: load_object_async cancelled
; LOAD-DAG: load_object_async cancelled
; LOAD-DAG: Handled outstanding cache requests
; LOAD:     cas_dispose

;; The plugin doesn't stop the loads when they are cancelled. ThinLTO waits for
;; them for a limited time, then abandons them and keeps the CAS alive, so the
;; process exits long before they complete.
; RUN: %{lto} %t/a.bc %t/b.bc -thinlto-cache-timeout-ms=400 -thinlto-cache-cancel-timeout-ms=100 \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas3?upstream-path=%t/upstream1:async-load-delay-ms=20000:ignore-cancel:log-dispose \
; RUN:   2>&1 | %{filecheck} --check-prefix=ABANDON

; ABANDON:     Handled outstanding cache requests
; ABANDON:     Abandoned outstanding cache requests
; ABANDON-NOT: load_object_async {{cancelled|downstream end}}
; ABANDON-NOT: cas_dispose

;; The cancelled loads complete after ThinLTO stopped waiting for the cache, but
;; before it stopped waiting for them, so it releases the CAS afterwards.
; RUN: %{lto} %t/a.bc %t/b.bc -thinlto-cache-timeout-ms=200 -thinlto-cache-cancel-timeout-ms=10000 \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas4?upstream-path=%t/upstream1:async-load-delay-ms=400:ignore-cancel:log-dispose \
; RUN:   2>&1 | %{filecheck} --check-prefix=LATE --implicit-check-not=Abandoned

; LATE:     Handled outstanding cache requests
; LATE-NOT: LTO cache
; LATE:     load_object_async cancelled
; LATE:     load_object_async cancelled
; LATE:     cas_dispose
; LATE-NOT: LTO cache

;; The cancelled loads complete after ThinLTO abandoned them, while the process
;; is still running.
; RUN: %{lto} %t/a.bc %t/b.bc -thinlto-cache-timeout-ms=200 -thinlto-cache-cancel-timeout-ms=0 \
; RUN:   -thinlto-wait-after-run-ms=1000 \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas8?upstream-path=%t/upstream1:async-load-delay-ms=400:ignore-cancel:log-dispose \
; RUN:   2>&1 | %{filecheck} --check-prefix=ABANDON-LATE --implicit-check-not=cas_dispose

; ABANDON-LATE:     Handled outstanding cache requests
; ABANDON-LATE:     Abandoned outstanding cache requests
; ABANDON-LATE-NOT: LTO cache
; ABANDON-LATE:     load_object_async cancelled
; ABANDON-LATE:     load_object_async cancelled
; ABANDON-LATE-NOT: LTO cache

;; Nothing is cached, and updating the cache takes longer than ThinLTO waits, so
;; it cancels the updates.
; RUN: %{lto} %t/a.bc %t/b.bc -thinlto-cache-timeout-ms=200 -thinlto-wait-after-run-ms=1000 \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas5?upstream-path=%t/upstream5:async-put-delay-ms=20000 \
; RUN:   2>&1 | %{filecheck} --check-prefix=PUT

; PUT-NOT:  LTO cache update
; PUT-DAG:  Handled outstanding cache requests
; PUT-DAG:  actioncache_put_for_digest_async cancelled
; PUT-DAG:  actioncache_put_for_digest_async cancelled
; PUT-NOT:  LTO cache

;; Only a.bc is cached. Its delayed cache hit is the last cache read to
;; complete, and its callback stores the object of b.bc to update the cache,
;; which completes after ThinLTO stopped waiting for the cache update.
; RUN: %{populate} %t/a.bc \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas6?upstream-path=%t/upstream6:no-logging=1
; RUN: %{lto} %t/a.bc %t/b.bc -thinlto-cache-timeout-ms=400 -thinlto-wait-after-run-ms=1000 \
; RUN:   -thinlto-cache-dir plugin:%{plugin}:%t/cas7?upstream-path=%t/upstream6:no-logging=1:async-load-delay-ms=200:callback-store-delay-ms=800 \
; RUN:   2>&1 | %{filecheck} --check-prefix=STORE

; STORE:     LTO cache load
; STORE:     Handled outstanding cache requests
; STORE-NOT: LTO cache

;--- a.ll
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-apple-macosx10.11.0"

define void @a() {
  ret void
}

;--- b.ll
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "x86_64-apple-macosx10.11.0"

define void @b() {
  ret void
}
