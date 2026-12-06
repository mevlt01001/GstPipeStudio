# David Parnas's Modularity Principles (Reference)

## Foundational Papers

1. **D. L. Parnas (1972) — *On the Criteria To Be Used in Decomposing Systems into Modules*** (`CACM 15(12)`):
   - Contrasts *flowchart decomposition* (modules = sequential processing stages) with *information hiding* (modules = likely-to-change design decisions).
   - A module's interface should be insensitive to changes in its internal representation.
2. **D. L. Parnas (1972) — *A Technique for Software Module Specification with Examples*** (`CACM 15(5)`):
   - Specifies modules externally by observable effects and invariants without exposing internal data structures.
3. **D. L. Parnas (1974) — *On a "Buzzword": Hierarchical Structure*** (`IFIP Congress`):
   - Warns against conflating *part-of* (module decomposition tree), *uses* (correctness dependency hierarchy), and *control* (call/process structure).
4. **D. L. Parnas (1976) — *On the Design and Development of Program Families*** (`IEEE TSE 2(1)`):
   - Treats related variants as a *family* built from shared minimal subsets and deferred design decisions rather than editing one monolith per variant.
5. **D. L. Parnas (1979) — *Designing Software for Ease of Extension and Contraction*** (`IEEE TSE 5(2)`):
   - Defines **uses** precisely: *A uses B* when *A*'s correctness depends on *B* functioning correctly.
   - Shows that an acyclic `uses` hierarchy makes minimal subsets (contraction) and incremental additions (extension) possible without hidden runtime breakage.
6. **D. L. Parnas, P. C. Clements, D. M. Weiss (1985) — *The Modular Structure of Complex Systems*** (`IEEE TSE 11(3)`, A-7E):
   - Organizes the Module Guide into three top-level secret categories:
     - **Hardware-Hiding:** Device interfaces and extended-computer/platform abstractions.
     - **Behavior-Hiding:** Modules whose secrets are external requirements (values, modes, user-visible rules).
     - **Software-Decision:** Internal algorithms, data structures, and scheduling choices hidden from both hardware and requirements.
7. **D. L. Parnas, P. C. Clements (1986) — *A Rational Design Process: How and Why to Fake It*** (`IEEE TSE 12(2)`):
   - Explains why maintainable systems require retrospective, disciplined documentation (Module Guide + Abstract Interfaces) kept synchronized with reality.
8. **D. L. Parnas (1994) — *Software Aging*** (`ICSE 16`):
   - Identifies two mechanisms of degradation: *lack of movement* (falling behind the environment) and *ignorant surgery* (patches that violate design boundaries).
