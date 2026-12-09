    STRUCT RELOC_WORK
active        DS 1
keep          DS 1
patch         DS 1
kind          DS 1
align         DS 1
externalSum   DS 1
cross         DS 1
crossAdd      DS 1
tableOffset   DS 2
tableBytes    DS 2
tableSum      DS 2
originalLoad  DS 2
originalEntry DS 2
originalEnd   DS 2
base          DS 2
remaining     DS 2
bufferLeft    DS 1
cursor        DS 2
pair          DS 2
minimum       DS 2
next          DS 2
position      DS 2
blockEnd      DS 2
tableHandle   DS FILE_HANDLE
tableBuffer   DS 128
    ENDS
