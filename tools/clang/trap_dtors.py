"""trap_dtors.py OBJDIR [OBJDIR...]: clang compiles the deleting destructor (??_G) of an abstract class as a lone ud2
(CGClass.cpp EmitDestructorBody: "non-base destructors" of an abstract class are never used in C++). vc71 emits a
working one as a COMDAT in every object that uses the class, and retail's layout (the plan, vc71 callers) reaches
it, so a clang trap copy that wins the link crashes (c_ui_widget's at the main menu, 2026-12-29).
This makes every such trap copy file-private, in place, so the link takes a working copy from a vc71 object or a
helper. Prints the names it changed."""
import os, sys, struct
sys.path.insert(0, '/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff

def fix(path):
    c = Coff(path); d = bytearray(c.d)
    symptr = struct.unpack_from('<I', d, 8)[0]; optsz = struct.unpack_from('<H', d, 16)[0]
    done = []
    for y in c.symbols:
        if y.section <= 0 or y.storage != 2 or not y.name.startswith('??_G'): continue
        s = c.sections[y.section - 1]
        if not (s.flags & 0x20) or not s.data or s.data[y.value:y.value + 2] != b'\x0f\x0b': continue
        d[symptr + y.index * 18 + 16] = 3                        # file-private
        if s.flags & 0x1000:                                     # a COMDAT: make it ordinary, as rewrite does
            struct.pack_into('<I', d, 20 + optsz + (s.index - 1) * 40 + 36, s.flags & ~0x1000)
        done.append(y.name)
    if done: open(path, 'wb').write(d)
    return done

n = 0
for od in sys.argv[1:]:
    for f in sorted(os.listdir(od)):
        if f.endswith('.obj'):
            for name in fix(os.path.join(od, f)): print(f, name); n += 1
print('trap destructors made file-private:', n)
