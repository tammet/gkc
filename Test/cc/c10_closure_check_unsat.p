% A test of the congruence closure that does not depend on a proof (the key ground_cc_check):
% 200 constants c0..c199, the atoms p(h(f(c_i)),g(c_i,c_j)) with j = (7i+3) mod 200, the
% equalities c_i = c_(i+1) in a random order (Python random.seed(7), shuffle), and the goal
% f(c0) != f(c199). Made by a script of 2026-11-30. A signature table that keeps the entries
% of terms under their old signatures leaves 8 classes more than a naive closure here.
fof(u0,axiom,p(h(f(c0)),g(c0,c3))).
fof(u1,axiom,p(h(f(c1)),g(c1,c10))).
fof(u2,axiom,p(h(f(c2)),g(c2,c17))).
fof(u3,axiom,p(h(f(c3)),g(c3,c24))).
fof(u4,axiom,p(h(f(c4)),g(c4,c31))).
fof(u5,axiom,p(h(f(c5)),g(c5,c38))).
fof(u6,axiom,p(h(f(c6)),g(c6,c45))).
fof(u7,axiom,p(h(f(c7)),g(c7,c52))).
fof(u8,axiom,p(h(f(c8)),g(c8,c59))).
fof(u9,axiom,p(h(f(c9)),g(c9,c66))).
fof(u10,axiom,p(h(f(c10)),g(c10,c73))).
fof(u11,axiom,p(h(f(c11)),g(c11,c80))).
fof(u12,axiom,p(h(f(c12)),g(c12,c87))).
fof(u13,axiom,p(h(f(c13)),g(c13,c94))).
fof(u14,axiom,p(h(f(c14)),g(c14,c101))).
fof(u15,axiom,p(h(f(c15)),g(c15,c108))).
fof(u16,axiom,p(h(f(c16)),g(c16,c115))).
fof(u17,axiom,p(h(f(c17)),g(c17,c122))).
fof(u18,axiom,p(h(f(c18)),g(c18,c129))).
fof(u19,axiom,p(h(f(c19)),g(c19,c136))).
fof(u20,axiom,p(h(f(c20)),g(c20,c143))).
fof(u21,axiom,p(h(f(c21)),g(c21,c150))).
fof(u22,axiom,p(h(f(c22)),g(c22,c157))).
fof(u23,axiom,p(h(f(c23)),g(c23,c164))).
fof(u24,axiom,p(h(f(c24)),g(c24,c171))).
fof(u25,axiom,p(h(f(c25)),g(c25,c178))).
fof(u26,axiom,p(h(f(c26)),g(c26,c185))).
fof(u27,axiom,p(h(f(c27)),g(c27,c192))).
fof(u28,axiom,p(h(f(c28)),g(c28,c199))).
fof(u29,axiom,p(h(f(c29)),g(c29,c6))).
fof(u30,axiom,p(h(f(c30)),g(c30,c13))).
fof(u31,axiom,p(h(f(c31)),g(c31,c20))).
fof(u32,axiom,p(h(f(c32)),g(c32,c27))).
fof(u33,axiom,p(h(f(c33)),g(c33,c34))).
fof(u34,axiom,p(h(f(c34)),g(c34,c41))).
fof(u35,axiom,p(h(f(c35)),g(c35,c48))).
fof(u36,axiom,p(h(f(c36)),g(c36,c55))).
fof(u37,axiom,p(h(f(c37)),g(c37,c62))).
fof(u38,axiom,p(h(f(c38)),g(c38,c69))).
fof(u39,axiom,p(h(f(c39)),g(c39,c76))).
fof(u40,axiom,p(h(f(c40)),g(c40,c83))).
fof(u41,axiom,p(h(f(c41)),g(c41,c90))).
fof(u42,axiom,p(h(f(c42)),g(c42,c97))).
fof(u43,axiom,p(h(f(c43)),g(c43,c104))).
fof(u44,axiom,p(h(f(c44)),g(c44,c111))).
fof(u45,axiom,p(h(f(c45)),g(c45,c118))).
fof(u46,axiom,p(h(f(c46)),g(c46,c125))).
fof(u47,axiom,p(h(f(c47)),g(c47,c132))).
fof(u48,axiom,p(h(f(c48)),g(c48,c139))).
fof(u49,axiom,p(h(f(c49)),g(c49,c146))).
fof(u50,axiom,p(h(f(c50)),g(c50,c153))).
fof(u51,axiom,p(h(f(c51)),g(c51,c160))).
fof(u52,axiom,p(h(f(c52)),g(c52,c167))).
fof(u53,axiom,p(h(f(c53)),g(c53,c174))).
fof(u54,axiom,p(h(f(c54)),g(c54,c181))).
fof(u55,axiom,p(h(f(c55)),g(c55,c188))).
fof(u56,axiom,p(h(f(c56)),g(c56,c195))).
fof(u57,axiom,p(h(f(c57)),g(c57,c2))).
fof(u58,axiom,p(h(f(c58)),g(c58,c9))).
fof(u59,axiom,p(h(f(c59)),g(c59,c16))).
fof(u60,axiom,p(h(f(c60)),g(c60,c23))).
fof(u61,axiom,p(h(f(c61)),g(c61,c30))).
fof(u62,axiom,p(h(f(c62)),g(c62,c37))).
fof(u63,axiom,p(h(f(c63)),g(c63,c44))).
fof(u64,axiom,p(h(f(c64)),g(c64,c51))).
fof(u65,axiom,p(h(f(c65)),g(c65,c58))).
fof(u66,axiom,p(h(f(c66)),g(c66,c65))).
fof(u67,axiom,p(h(f(c67)),g(c67,c72))).
fof(u68,axiom,p(h(f(c68)),g(c68,c79))).
fof(u69,axiom,p(h(f(c69)),g(c69,c86))).
fof(u70,axiom,p(h(f(c70)),g(c70,c93))).
fof(u71,axiom,p(h(f(c71)),g(c71,c100))).
fof(u72,axiom,p(h(f(c72)),g(c72,c107))).
fof(u73,axiom,p(h(f(c73)),g(c73,c114))).
fof(u74,axiom,p(h(f(c74)),g(c74,c121))).
fof(u75,axiom,p(h(f(c75)),g(c75,c128))).
fof(u76,axiom,p(h(f(c76)),g(c76,c135))).
fof(u77,axiom,p(h(f(c77)),g(c77,c142))).
fof(u78,axiom,p(h(f(c78)),g(c78,c149))).
fof(u79,axiom,p(h(f(c79)),g(c79,c156))).
fof(u80,axiom,p(h(f(c80)),g(c80,c163))).
fof(u81,axiom,p(h(f(c81)),g(c81,c170))).
fof(u82,axiom,p(h(f(c82)),g(c82,c177))).
fof(u83,axiom,p(h(f(c83)),g(c83,c184))).
fof(u84,axiom,p(h(f(c84)),g(c84,c191))).
fof(u85,axiom,p(h(f(c85)),g(c85,c198))).
fof(u86,axiom,p(h(f(c86)),g(c86,c5))).
fof(u87,axiom,p(h(f(c87)),g(c87,c12))).
fof(u88,axiom,p(h(f(c88)),g(c88,c19))).
fof(u89,axiom,p(h(f(c89)),g(c89,c26))).
fof(u90,axiom,p(h(f(c90)),g(c90,c33))).
fof(u91,axiom,p(h(f(c91)),g(c91,c40))).
fof(u92,axiom,p(h(f(c92)),g(c92,c47))).
fof(u93,axiom,p(h(f(c93)),g(c93,c54))).
fof(u94,axiom,p(h(f(c94)),g(c94,c61))).
fof(u95,axiom,p(h(f(c95)),g(c95,c68))).
fof(u96,axiom,p(h(f(c96)),g(c96,c75))).
fof(u97,axiom,p(h(f(c97)),g(c97,c82))).
fof(u98,axiom,p(h(f(c98)),g(c98,c89))).
fof(u99,axiom,p(h(f(c99)),g(c99,c96))).
fof(u100,axiom,p(h(f(c100)),g(c100,c103))).
fof(u101,axiom,p(h(f(c101)),g(c101,c110))).
fof(u102,axiom,p(h(f(c102)),g(c102,c117))).
fof(u103,axiom,p(h(f(c103)),g(c103,c124))).
fof(u104,axiom,p(h(f(c104)),g(c104,c131))).
fof(u105,axiom,p(h(f(c105)),g(c105,c138))).
fof(u106,axiom,p(h(f(c106)),g(c106,c145))).
fof(u107,axiom,p(h(f(c107)),g(c107,c152))).
fof(u108,axiom,p(h(f(c108)),g(c108,c159))).
fof(u109,axiom,p(h(f(c109)),g(c109,c166))).
fof(u110,axiom,p(h(f(c110)),g(c110,c173))).
fof(u111,axiom,p(h(f(c111)),g(c111,c180))).
fof(u112,axiom,p(h(f(c112)),g(c112,c187))).
fof(u113,axiom,p(h(f(c113)),g(c113,c194))).
fof(u114,axiom,p(h(f(c114)),g(c114,c1))).
fof(u115,axiom,p(h(f(c115)),g(c115,c8))).
fof(u116,axiom,p(h(f(c116)),g(c116,c15))).
fof(u117,axiom,p(h(f(c117)),g(c117,c22))).
fof(u118,axiom,p(h(f(c118)),g(c118,c29))).
fof(u119,axiom,p(h(f(c119)),g(c119,c36))).
fof(u120,axiom,p(h(f(c120)),g(c120,c43))).
fof(u121,axiom,p(h(f(c121)),g(c121,c50))).
fof(u122,axiom,p(h(f(c122)),g(c122,c57))).
fof(u123,axiom,p(h(f(c123)),g(c123,c64))).
fof(u124,axiom,p(h(f(c124)),g(c124,c71))).
fof(u125,axiom,p(h(f(c125)),g(c125,c78))).
fof(u126,axiom,p(h(f(c126)),g(c126,c85))).
fof(u127,axiom,p(h(f(c127)),g(c127,c92))).
fof(u128,axiom,p(h(f(c128)),g(c128,c99))).
fof(u129,axiom,p(h(f(c129)),g(c129,c106))).
fof(u130,axiom,p(h(f(c130)),g(c130,c113))).
fof(u131,axiom,p(h(f(c131)),g(c131,c120))).
fof(u132,axiom,p(h(f(c132)),g(c132,c127))).
fof(u133,axiom,p(h(f(c133)),g(c133,c134))).
fof(u134,axiom,p(h(f(c134)),g(c134,c141))).
fof(u135,axiom,p(h(f(c135)),g(c135,c148))).
fof(u136,axiom,p(h(f(c136)),g(c136,c155))).
fof(u137,axiom,p(h(f(c137)),g(c137,c162))).
fof(u138,axiom,p(h(f(c138)),g(c138,c169))).
fof(u139,axiom,p(h(f(c139)),g(c139,c176))).
fof(u140,axiom,p(h(f(c140)),g(c140,c183))).
fof(u141,axiom,p(h(f(c141)),g(c141,c190))).
fof(u142,axiom,p(h(f(c142)),g(c142,c197))).
fof(u143,axiom,p(h(f(c143)),g(c143,c4))).
fof(u144,axiom,p(h(f(c144)),g(c144,c11))).
fof(u145,axiom,p(h(f(c145)),g(c145,c18))).
fof(u146,axiom,p(h(f(c146)),g(c146,c25))).
fof(u147,axiom,p(h(f(c147)),g(c147,c32))).
fof(u148,axiom,p(h(f(c148)),g(c148,c39))).
fof(u149,axiom,p(h(f(c149)),g(c149,c46))).
fof(u150,axiom,p(h(f(c150)),g(c150,c53))).
fof(u151,axiom,p(h(f(c151)),g(c151,c60))).
fof(u152,axiom,p(h(f(c152)),g(c152,c67))).
fof(u153,axiom,p(h(f(c153)),g(c153,c74))).
fof(u154,axiom,p(h(f(c154)),g(c154,c81))).
fof(u155,axiom,p(h(f(c155)),g(c155,c88))).
fof(u156,axiom,p(h(f(c156)),g(c156,c95))).
fof(u157,axiom,p(h(f(c157)),g(c157,c102))).
fof(u158,axiom,p(h(f(c158)),g(c158,c109))).
fof(u159,axiom,p(h(f(c159)),g(c159,c116))).
fof(u160,axiom,p(h(f(c160)),g(c160,c123))).
fof(u161,axiom,p(h(f(c161)),g(c161,c130))).
fof(u162,axiom,p(h(f(c162)),g(c162,c137))).
fof(u163,axiom,p(h(f(c163)),g(c163,c144))).
fof(u164,axiom,p(h(f(c164)),g(c164,c151))).
fof(u165,axiom,p(h(f(c165)),g(c165,c158))).
fof(u166,axiom,p(h(f(c166)),g(c166,c165))).
fof(u167,axiom,p(h(f(c167)),g(c167,c172))).
fof(u168,axiom,p(h(f(c168)),g(c168,c179))).
fof(u169,axiom,p(h(f(c169)),g(c169,c186))).
fof(u170,axiom,p(h(f(c170)),g(c170,c193))).
fof(u171,axiom,p(h(f(c171)),g(c171,c0))).
fof(u172,axiom,p(h(f(c172)),g(c172,c7))).
fof(u173,axiom,p(h(f(c173)),g(c173,c14))).
fof(u174,axiom,p(h(f(c174)),g(c174,c21))).
fof(u175,axiom,p(h(f(c175)),g(c175,c28))).
fof(u176,axiom,p(h(f(c176)),g(c176,c35))).
fof(u177,axiom,p(h(f(c177)),g(c177,c42))).
fof(u178,axiom,p(h(f(c178)),g(c178,c49))).
fof(u179,axiom,p(h(f(c179)),g(c179,c56))).
fof(u180,axiom,p(h(f(c180)),g(c180,c63))).
fof(u181,axiom,p(h(f(c181)),g(c181,c70))).
fof(u182,axiom,p(h(f(c182)),g(c182,c77))).
fof(u183,axiom,p(h(f(c183)),g(c183,c84))).
fof(u184,axiom,p(h(f(c184)),g(c184,c91))).
fof(u185,axiom,p(h(f(c185)),g(c185,c98))).
fof(u186,axiom,p(h(f(c186)),g(c186,c105))).
fof(u187,axiom,p(h(f(c187)),g(c187,c112))).
fof(u188,axiom,p(h(f(c188)),g(c188,c119))).
fof(u189,axiom,p(h(f(c189)),g(c189,c126))).
fof(u190,axiom,p(h(f(c190)),g(c190,c133))).
fof(u191,axiom,p(h(f(c191)),g(c191,c140))).
fof(u192,axiom,p(h(f(c192)),g(c192,c147))).
fof(u193,axiom,p(h(f(c193)),g(c193,c154))).
fof(u194,axiom,p(h(f(c194)),g(c194,c161))).
fof(u195,axiom,p(h(f(c195)),g(c195,c168))).
fof(u196,axiom,p(h(f(c196)),g(c196,c175))).
fof(u197,axiom,p(h(f(c197)),g(c197,c182))).
fof(u198,axiom,p(h(f(c198)),g(c198,c189))).
fof(u199,axiom,p(h(f(c199)),g(c199,c196))).
fof(e28,axiom,c28 = c29).
fof(e4,axiom,c4 = c5).
fof(e41,axiom,c41 = c42).
fof(e150,axiom,c150 = c151).
fof(e81,axiom,c81 = c82).
fof(e102,axiom,c102 = c103).
fof(e120,axiom,c120 = c121).
fof(e156,axiom,c156 = c157).
fof(e13,axiom,c13 = c14).
fof(e64,axiom,c64 = c65).
fof(e121,axiom,c121 = c122).
fof(e86,axiom,c86 = c87).
fof(e6,axiom,c6 = c7).
fof(e67,axiom,c67 = c68).
fof(e75,axiom,c75 = c76).
fof(e3,axiom,c3 = c4).
fof(e94,axiom,c94 = c95).
fof(e105,axiom,c105 = c106).
fof(e29,axiom,c29 = c30).
fof(e165,axiom,c165 = c166).
fof(e114,axiom,c114 = c115).
fof(e25,axiom,c25 = c26).
fof(e128,axiom,c128 = c129).
fof(e1,axiom,c1 = c2).
fof(e33,axiom,c33 = c34).
fof(e66,axiom,c66 = c67).
fof(e32,axiom,c32 = c33).
fof(e115,axiom,c115 = c116).
fof(e197,axiom,c197 = c198).
fof(e157,axiom,c157 = c158).
fof(e113,axiom,c113 = c114).
fof(e180,axiom,c180 = c181).
fof(e130,axiom,c130 = c131).
fof(e179,axiom,c179 = c180).
fof(e186,axiom,c186 = c187).
fof(e132,axiom,c132 = c133).
fof(e178,axiom,c178 = c179).
fof(e193,axiom,c193 = c194).
fof(e72,axiom,c72 = c73).
fof(e47,axiom,c47 = c48).
fof(e37,axiom,c37 = c38).
fof(e177,axiom,c177 = c178).
fof(e0,axiom,c0 = c1).
fof(e139,axiom,c139 = c140).
fof(e42,axiom,c42 = c43).
fof(e69,axiom,c69 = c70).
fof(e83,axiom,c83 = c84).
fof(e168,axiom,c168 = c169).
fof(e112,axiom,c112 = c113).
fof(e110,axiom,c110 = c111).
fof(e123,axiom,c123 = c124).
fof(e167,axiom,c167 = c168).
fof(e103,axiom,c103 = c104).
fof(e184,axiom,c184 = c185).
fof(e151,axiom,c151 = c152).
fof(e79,axiom,c79 = c80).
fof(e181,axiom,c181 = c182).
fof(e68,axiom,c68 = c69).
fof(e55,axiom,c55 = c56).
fof(e98,axiom,c98 = c99).
fof(e162,axiom,c162 = c163).
fof(e90,axiom,c90 = c91).
fof(e164,axiom,c164 = c165).
fof(e35,axiom,c35 = c36).
fof(e51,axiom,c51 = c52).
fof(e91,axiom,c91 = c92).
fof(e154,axiom,c154 = c155).
fof(e10,axiom,c10 = c11).
fof(e100,axiom,c100 = c101).
fof(e70,axiom,c70 = c71).
fof(e50,axiom,c50 = c51).
fof(e174,axiom,c174 = c175).
fof(e175,axiom,c175 = c176).
fof(e84,axiom,c84 = c85).
fof(e27,axiom,c27 = c28).
fof(e135,axiom,c135 = c136).
fof(e99,axiom,c99 = c100).
fof(e188,axiom,c188 = c189).
fof(e118,axiom,c118 = c119).
fof(e45,axiom,c45 = c46).
fof(e59,axiom,c59 = c60).
fof(e2,axiom,c2 = c3).
fof(e106,axiom,c106 = c107).
fof(e49,axiom,c49 = c50).
fof(e124,axiom,c124 = c125).
fof(e125,axiom,c125 = c126).
fof(e159,axiom,c159 = c160).
fof(e198,axiom,c198 = c199).
fof(e39,axiom,c39 = c40).
fof(e7,axiom,c7 = c8).
fof(e117,axiom,c117 = c118).
fof(e183,axiom,c183 = c184).
fof(e89,axiom,c89 = c90).
fof(e60,axiom,c60 = c61).
fof(e172,axiom,c172 = c173).
fof(e163,axiom,c163 = c164).
fof(e8,axiom,c8 = c9).
fof(e58,axiom,c58 = c59).
fof(e171,axiom,c171 = c172).
fof(e133,axiom,c133 = c134).
fof(e187,axiom,c187 = c188).
fof(e44,axiom,c44 = c45).
fof(e88,axiom,c88 = c89).
fof(e145,axiom,c145 = c146).
fof(e40,axiom,c40 = c41).
fof(e104,axiom,c104 = c105).
fof(e195,axiom,c195 = c196).
fof(e73,axiom,c73 = c74).
fof(e71,axiom,c71 = c72).
fof(e97,axiom,c97 = c98).
fof(e122,axiom,c122 = c123).
fof(e85,axiom,c85 = c86).
fof(e5,axiom,c5 = c6).
fof(e192,axiom,c192 = c193).
fof(e131,axiom,c131 = c132).
fof(e19,axiom,c19 = c20).
fof(e43,axiom,c43 = c44).
fof(e96,axiom,c96 = c97).
fof(e21,axiom,c21 = c22).
fof(e53,axiom,c53 = c54).
fof(e65,axiom,c65 = c66).
fof(e153,axiom,c153 = c154).
fof(e185,axiom,c185 = c186).
fof(e77,axiom,c77 = c78).
fof(e158,axiom,c158 = c159).
fof(e173,axiom,c173 = c174).
fof(e190,axiom,c190 = c191).
fof(e87,axiom,c87 = c88).
fof(e126,axiom,c126 = c127).
fof(e134,axiom,c134 = c135).
fof(e20,axiom,c20 = c21).
fof(e62,axiom,c62 = c63).
fof(e152,axiom,c152 = c153).
fof(e63,axiom,c63 = c64).
fof(e76,axiom,c76 = c77).
fof(e92,axiom,c92 = c93).
fof(e116,axiom,c116 = c117).
fof(e119,axiom,c119 = c120).
fof(e80,axiom,c80 = c81).
fof(e109,axiom,c109 = c110).
fof(e136,axiom,c136 = c137).
fof(e127,axiom,c127 = c128).
fof(e52,axiom,c52 = c53).
fof(e169,axiom,c169 = c170).
fof(e16,axiom,c16 = c17).
fof(e140,axiom,c140 = c141).
fof(e191,axiom,c191 = c192).
fof(e95,axiom,c95 = c96).
fof(e48,axiom,c48 = c49).
fof(e155,axiom,c155 = c156).
fof(e148,axiom,c148 = c149).
fof(e26,axiom,c26 = c27).
fof(e46,axiom,c46 = c47).
fof(e143,axiom,c143 = c144).
fof(e78,axiom,c78 = c79).
fof(e146,axiom,c146 = c147).
fof(e30,axiom,c30 = c31).
fof(e138,axiom,c138 = c139).
fof(e36,axiom,c36 = c37).
fof(e182,axiom,c182 = c183).
fof(e74,axiom,c74 = c75).
fof(e34,axiom,c34 = c35).
fof(e142,axiom,c142 = c143).
fof(e11,axiom,c11 = c12).
fof(e56,axiom,c56 = c57).
fof(e194,axiom,c194 = c195).
fof(e196,axiom,c196 = c197).
fof(e170,axiom,c170 = c171).
fof(e147,axiom,c147 = c148).
fof(e176,axiom,c176 = c177).
fof(e189,axiom,c189 = c190).
fof(e160,axiom,c160 = c161).
fof(e161,axiom,c161 = c162).
fof(e57,axiom,c57 = c58).
fof(e31,axiom,c31 = c32).
fof(e144,axiom,c144 = c145).
fof(e15,axiom,c15 = c16).
fof(e108,axiom,c108 = c109).
fof(e141,axiom,c141 = c142).
fof(e23,axiom,c23 = c24).
fof(e61,axiom,c61 = c62).
fof(e17,axiom,c17 = c18).
fof(e107,axiom,c107 = c108).
fof(e111,axiom,c111 = c112).
fof(e22,axiom,c22 = c23).
fof(e9,axiom,c9 = c10).
fof(e54,axiom,c54 = c55).
fof(e129,axiom,c129 = c130).
fof(e14,axiom,c14 = c15).
fof(e149,axiom,c149 = c150).
fof(e93,axiom,c93 = c94).
fof(e24,axiom,c24 = c25).
fof(e137,axiom,c137 = c138).
fof(e18,axiom,c18 = c19).
fof(e12,axiom,c12 = c13).
fof(e166,axiom,c166 = c167).
fof(e101,axiom,c101 = c102).
fof(e38,axiom,c38 = c39).
fof(e82,axiom,c82 = c83).
fof(goal,axiom,f(c0) != f(c199)).
