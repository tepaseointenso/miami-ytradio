/* Names lookup hook (site 0x1F6B340, cave 0xE803400 in the own block). For key 0xFD094486 (the hidden station that
   becomes Custom) it runs the game's own lookup and records the real text object (CAP_OBJ) and a hit count, then
   returns that object unchanged. The payload swaps the object's string pointer to its own buffers (VI-Patch ri_label,
   method from lowbit's viradio).
   Song and artist lines (vi-ytm 1.0.4): the wheel script draws a station's song as the texts "<id>S" and "<id>A", <id>
   being the text id of the station's current track. The payload writes the two keys of the hidden station's track
   (TT_KEYS: song, artist; 0 = none) and the hook records their real text objects (TT_OBJS) the same way, so the payload
   can point them at our song and artist. The wheel fetches a text again only when the track's text id changes, so on
   every song change the payload switches that id between the real one and an id of ours that has no game text
   (TT_KEYS +8: its song and artist keys): for those keys the hook answers the same two objects.
   First view (vi-ytm 1.0.4): for the station name, song and artist the hook also puts the payload's current text
   (LBL_PTR, TT_PTRS; 0 = none yet) in the object right away, so the wheel never shows the hidden station's own name or
   song before the payload's loop gets to it.
   Game language (vi-ytm 2.0.1): for key 0x9AB3B1B1 (the wheel's "Vehicle" label, "Vehículo" in Spanish) the hook records
   the real text object (LANG_OBJ); the payload reads its words to follow the game's language instead of the console's.
   Every other key goes straight to the original code. */
.text
.global radio_name_hook
radio_name_hook:
 cmpl $0xfd094486,%esi
 je station
 cmpl $0x9ab3b1b1,%esi
 je langkey
 movl TT_KEYS(%rip),%eax
 testl %eax,%eax
 jz original
 cmpl %eax,%esi
 je song
 cmpl TT_KEYS+4(%rip),%esi
 je artist
 cmpl TT_KEYS+8(%rip),%esi
 je song_alt
 cmpl TT_KEYS+12(%rip),%esi
 je artist_alt
 jmp original
song_alt:
 movq TT_OBJS(%rip),%rax
 testq %rax,%rax
 jz original
 ret
artist_alt:
 movq TT_OBJS+8(%rip),%rax
 testq %rax,%rax
 jz original
 ret
langkey:
 subq $8,%rsp
 call original
 addq $8,%rsp
 movq %rax,LANG_OBJ(%rip)
 ret
station:
 subq $8,%rsp
 call original
 addq $8,%rsp
 movq %rax,CAP_OBJ(%rip)
 lock incl CAP_HITS(%rip)
 movq LBL_PTR(%rip),%rcx
 jmp setstr
song:
 subq $8,%rsp
 call original
 addq $8,%rsp
 movq %rax,TT_OBJS(%rip)
 movq TT_PTRS(%rip),%rcx
 jmp setstr
artist:
 subq $8,%rsp
 call original
 addq $8,%rsp
 movq %rax,TT_OBJS+8(%rip)
 movq TT_PTRS+8(%rip),%rcx
setstr:
 testq %rax,%rax
 jz done
 testq %rcx,%rcx
 jz done
 movq %rcx,8(%rax)
done:
 ret
original:
 pushq %rbp
 movq %rsp,%rbp
 pushq %r15
 pushq %r14
 jmp NAME_RETURN
