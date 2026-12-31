; Read-only signature fixture for the simulated VM. No control flow enters this segment.
extern mockThreads:qword
extern mockPrograms:byte
extern mockCurrent:qword
extern mockSeed:qword
extern mockBuckets:byte

.code
public fixtureMarker
fixtureMarker label byte
    mov rax, qword ptr [mockThreads]
    db 0FFh, 0C2h
    lea rcx, mockPrograms
    db 0E8h, 0, 0, 0, 0, 08Bh, 048h, 0, 089h, 08Bh
    mov rsi, qword ptr [mockCurrent]
    db 048h, 08Dh, 015h
    mov r8, qword ptr [mockSeed]
    db 04Ch, 08Bh, 0C9h, 049h, 0F7h, 0D1h
    db 23 dup(090h)
    lea rcx, mockBuckets
end
