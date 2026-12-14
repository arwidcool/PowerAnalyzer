"""SDK sources include debug.h: put include/ on the global path (the project path has spaces)."""
Import("env")
env.Append(CPPPATH=[env.subst("$PROJECT_INCLUDE_DIR")])
