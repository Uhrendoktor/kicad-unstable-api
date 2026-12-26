C++ helper reference
====================

KUA's C++ header is a small convenience layer over the same C capability ABI. It does not expose KiCad C++ objects or wrap wxWidgets methods. The borrowed `wxWindow` helper is non-owning and GUI-thread-only; plugin-owned UI continues to use wxWidgets directly against the runtime loaded by KiCad.

- [Open the generated C++ SDK header reference](../../doxygen/kua_8hpp.html)
- [Browse the complete generated Doxygen reference](../../doxygen/index.html)
