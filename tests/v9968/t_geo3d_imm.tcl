source [file join [file dirname [info script]] lib.tcl]
# Geo3D immediate mode (ports #9D index, #9F data): results compared with
# the geo3d reference model (sim/gen_vectors.py of alexmoncks/V9968_Cartridge).
proc g3w {idx bytes} { out 0x9D $idx; foreach b $bytes { out 0x9F $b } }
proc g3r {idx n} { out 0x9D $idx; set r {}; for {set i 0} {$i < $n} {incr i} { lappend r [debug read ioports 0x9F]; out 0x9D [expr {$idx + $i + 1}] }; return $r }
set throttle off
after time 1 {
  check "Geo3D ID register (v2.0)" [lindex [g3r 0x49 1] 0] 0x20
  g3w 0x00 {219 243 78 103 3 193 0 45 24 201 70 157 176 143 213 222 65 223 151 255 48 1 188 13 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {123 253 130 250 104 0}
  set got [g3r 0x30 7]; if {$got ne {44 0 74 0 203 20 0}} { puts stderr "FAIL vector 0: got $got expected {44 0 74 0 203 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {152 248 149 86 240 170 47 245 166 170 17 170 28 135 85 2 231 12 79 255 181 255 98 6 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {225 255 3 0 188 255}
  set got [g3r 0x30 7]; if {$got ne {119 0 105 0 142 6 0}} { puts stderr "FAIL vector 1: got $got expected {119 0 105 0 142 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {62 7 1 62 28 14 170 250 190 14 243 193 163 192 217 5 214 6 55 1 185 255 9 2 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {72 252 18 5 255 255}
  set got [g3r 0x30 7]; if {$got ne {246 0 82 0 46 6 0}} { puts stderr "FAIL vector 2: got $got expected {246 0 82 0 46 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {31 18 64 26 146 2 203 247 166 2 209 30 17 25 228 237 59 8 228 254 175 255 108 22 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {218 255 220 255 253 255}
  set got [g3r 0x30 7]; if {$got ne {118 0 108 0 102 22 0}} { puts stderr "FAIL vector 3: got $got expected {118 0 108 0 102 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {223 25 168 5 10 238 188 18 48 245 149 23 25 254 107 226 243 243 117 254 88 1 14 14 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {69 0 56 0 207 255}
  set got [g3r 0x30 7]; if {$got ne {79 0 58 0 251 13 0}} { puts stderr "FAIL vector 4: got $got expected {79 0 58 0 251 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {43 39 141 157 85 196 78 36 96 70 184 163 63 109 233 11 15 52 217 0 148 254 190 21 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {185 254 223 2 138 249}
  set got [g3r 0x30 7]; if {$got ne {164 0 140 255 215 14 64}} { puts stderr "FAIL vector 5: got $got expected {164 0 140 255 215 14 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {105 236 128 196 199 151 149 244 12 106 154 197 120 119 97 0 84 233 183 255 37 1 74 4 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {186 6 8 1 242 252}
  set got [g3r 0x30 7]; if {$got ne {139 0 75 0 239 17 0}} { puts stderr "FAIL vector 6: got $got expected {139 0 75 0 239 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {206 7 176 60 61 237 214 54 6 240 31 227 239 223 114 243 14 202 118 0 246 0 129 9 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {74 0 226 255 180 255}
  set got [g3r 0x30 7]; if {$got ne {134 0 88 0 161 9 0}} { puts stderr "FAIL vector 7: got $got expected {134 0 88 0 161 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {45 48 125 224 9 228 237 2 33 216 250 49 249 213 26 217 109 227 143 0 242 1 172 12 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {227 255 13 0 190 255}
  set got [g3r 0x30 7]; if {$got ne {139 0 72 0 212 12 0}} { puts stderr "FAIL vector 8: got $got expected {139 0 72 0 212 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {34 249 30 63 235 247 100 228 185 245 47 199 172 198 100 253 85 28 186 0 40 255 94 14 194 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {58 255 89 254 177 254}
  set got [g3r 0x30 7]; if {$got ne {120 0 94 0 140 14 0}} { puts stderr "FAIL vector 9: got $got expected {120 0 94 0 140 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {68 57 190 148 167 1 176 100 25 53 59 213 1 37 130 21 209 113 213 254 36 0 170 13 210 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {122 4 173 253 148 255}
  set got [g3r 0x30 7]; if {$got ne {223 0 28 0 184 14 0}} { puts stderr "FAIL vector 10: got $got expected {223 0 28 0 184 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {200 255 176 231 50 235 60 0 206 20 176 231 0 32 175 255 9 0 183 255 208 0 99 16 43 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {240 3 106 253 55 254}
  set got [g3r 0x30 7]; if {$got ne {130 0 105 0 94 18 0}} { puts stderr "FAIL vector 11: got $got expected {130 0 105 0 94 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {203 225 237 7 251 6 88 6 135 30 203 248 142 247 149 250 157 225 220 254 136 254 180 1 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {90 1 165 251 229 252}
  set got [g3r 0x30 7]; if {$got ne {233 255 24 1 94 3 144}} { puts stderr "FAIL vector 12: got $got expected {233 255 24 1 94 3 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {148 67 61 34 31 95 45 155 40 31 106 60 163 248 142 143 180 45 129 254 30 1 248 8 132 3 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {223 254 167 1 146 255}
  set got [g3r 0x30 7]; if {$got ne {11 255 115 254 227 5 80}} { puts stderr "FAIL vector 13: got $got expected {11 255 115 254 227 5 80}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {74 24 253 244 176 17 244 243 106 226 33 254 255 16 195 250 102 229 70 0 231 255 119 4 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {54 1 84 254 40 254}
  set got [g3r 0x30 7]; if {$got ne {139 0 95 0 176 5 0}} { puts stderr "FAIL vector 14: got $got expected {139 0 95 0 176 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {232 23 62 21 217 254 93 237 192 21 69 14 66 10 3 246 158 28 211 255 154 0 224 16 3 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {36 1 48 254 103 0}
  set got [g3r 0x30 7]; if {$got ne {123 0 109 0 133 17 0}} { puts stderr "FAIL vector 15: got $got expected {123 0 109 0 133 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {34 247 241 52 217 34 188 206 98 16 148 218 32 216 253 223 124 38 87 255 244 1 38 1 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {55 6 43 6 151 1}
  set got [g3r 0x30 7]; if {$got ne {0 0 0 0 37 251 1}} { puts stderr "FAIL vector 16: got $got expected {0 0 0 0 37 251 1}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {51 230 238 18 211 255 155 15 112 21 234 17 183 10 92 14 124 229 142 255 225 254 119 15 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {44 0 183 255 248 255}
  set got [g3r 0x30 7]; if {$got ne {116 0 130 0 113 15 0}} { puts stderr "FAIL vector 17: got $got expected {116 0 130 0 113 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {79 21 173 226 65 203 177 231 162 200 247 20 196 200 14 13 109 226 226 254 101 254 27 12 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {209 255 203 255 245 255}
  set got [g3r 0x30 7]; if {$got ne {112 0 127 0 61 12 0}} { puts stderr "FAIL vector 18: got $got expected {112 0 127 0 61 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {13 153 245 63 223 9 210 16 137 8 33 120 126 62 17 103 238 239 22 1 49 1 47 11 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {179 255 244 0 45 1}
  set got [g3r 0x30 7]; if {$got ne {242 0 217 255 33 12 64}} { puts stderr "FAIL vector 19: got $got expected {242 0 217 255 33 12 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {157 255 52 249 188 224 74 240 204 228 27 6 32 228 108 15 254 252 112 1 39 0 197 18 212 3 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {106 255 128 0 150 253}
  set got [g3r 0x30 7]; if {$got ne {2 1 113 0 66 19 32}} { puts stderr "FAIL vector 20: got $got expected {2 1 113 0 66 19 32}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {3 0 123 181 233 159 253 255 23 96 123 181 154 121 4 0 1 0 172 1 164 0 209 10 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {69 0 16 0 208 255}
  set got [g3r 0x30 7]; if {$got ne {212 0 64 0 84 11 0}} { puts stderr "FAIL vector 21: got $got expected {212 0 64 0 84 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {162 14 0 55 70 29 219 247 128 31 227 200 59 194 225 8 51 14 86 0 228 0 88 5 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {192 255 27 0 226 255}
  set got [g3r 0x30 7]; if {$got ne {142 0 57 0 146 5 0}} { puts stderr "FAIL vector 22: got $got expected {142 0 57 0 146 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {0 254 59 193 173 243 18 192 101 2 46 254 63 2 65 12 57 193 221 0 243 255 148 8 84 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {194 255 182 255 106 1}
  set got [g3r 0x30 7]; if {$got ne {169 0 100 0 32 7 0}} { puts stderr "FAIL vector 23: got $got expected {169 0 100 0 32 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {79 240 70 212 251 211 166 2 42 210 150 44 3 194 29 9 12 13 10 0 22 254 88 21 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {168 0 196 0 241 255}
  set got [g3r 0x30 7]; if {$got ne {121 0 136 0 206 20 0}} { puts stderr "FAIL vector 24: got $got expected {121 0 136 0 206 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {38 227 137 232 234 203 196 205 163 238 166 35 204 228 244 56 104 245 44 1 172 1 242 4 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {204 254 112 255 155 254}
  set got [g3r 0x30 7]; if {$got ne {241 0 33 0 47 5 0}} { puts stderr "FAIL vector 25: got $got expected {241 0 33 0 47 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {204 138 100 32 106 255 89 32 33 117 139 4 199 1 57 4 125 134 254 255 32 1 120 21 20 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {31 0 188 255 80 0}
  set got [g3r 0x30 7]; if {$got ne {128 0 106 0 220 20 0}} { puts stderr "FAIL vector 26: got $got expected {128 0 106 0 220 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {247 247 195 17 159 230 184 1 111 26 245 17 237 30 37 3 105 248 185 1 94 255 213 21 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {172 255 170 255 58 0}
  set got [g3r 0x30 7]; if {$got ne {165 0 123 0 161 21 0}} { puts stderr "FAIL vector 27: got $got expected {165 0 123 0 161 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {158 1 153 21 143 23 103 238 75 20 155 238 82 229 237 243 230 12 79 255 170 255 99 20 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {24 252 61 5 202 0}
  set got [g3r 0x30 7]; if {$got ne {135 0 93 0 47 21 0}} { puts stderr "FAIL vector 28: got $got expected {135 0 93 0 47 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {186 164 190 224 5 74 51 55 2 57 36 92 157 197 194 102 102 227 187 255 71 1 194 18 165 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {126 254 15 255 237 255}
  set got [g3r 0x30 7]; if {$got ne {147 0 114 0 167 18 0}} { puts stderr "FAIL vector 29: got $got expected {147 0 114 0 167 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {48 48 126 248 142 214 145 225 66 206 160 229 226 226 145 39 250 214 188 255 179 254 100 12 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {40 255 187 1 83 0}
  set got [g3r 0x30 7]; if {$got ne {98 0 161 0 162 13 0}} { puts stderr "FAIL vector 30: got $got expected {98 0 161 0 162 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {236 195 8 12 130 237 140 0 47 203 221 219 242 233 235 221 122 49 205 254 117 0 52 17 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {230 255 250 255 7 0}
  set got [g3r 0x30 7]; if {$got ne {116 0 101 0 69 17 0}} { puts stderr "FAIL vector 31: got $got expected {116 0 101 0 69 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {10 0 76 6 144 134 166 250 174 134 181 249 133 134 88 5 61 0 146 255 204 0 179 6 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {62 254 186 255 172 0}
  set got [g3r 0x30 7]; if {$got ne {106 0 89 0 3 10 0}} { puts stderr "FAIL vector 32: got $got expected {106 0 89 0 3 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {39 193 24 12 46 0 190 8 198 44 227 44 91 8 27 44 98 210 95 1 87 1 156 2 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {222 255 232 255 213 255}
  set got [g3r 0x30 7]; if {$got ne {15 1 252 255 165 2 96}} { puts stderr "FAIL vector 33: got $got expected {15 1 252 255 165 2 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {175 42 167 34 195 32 74 217 130 255 246 50 217 27 50 202 162 20 199 254 255 254 89 5 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {240 255 254 255 94 0}
  set got [g3r 0x30 7]; if {$got ne {78 0 137 0 114 5 0}} { puts stderr "FAIL vector 34: got $got expected {78 0 137 0 114 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {229 214 21 232 44 213 228 5 31 198 172 26 77 207 48 13 96 39 42 255 87 255 10 6 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {229 255 234 255 241 255}
  set got [g3r 0x30 7]; if {$got ne {106 0 125 0 16 6 0}} { puts stderr "FAIL vector 35: got $got expected {106 0 125 0 16 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {132 207 36 150 240 220 88 104 109 226 2 201 89 39 252 203 161 102 84 0 63 255 243 16 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {109 7 59 6 76 2}
  set got [g3r 0x30 7]; if {$got ne {170 255 24 0 34 20 16}} { puts stderr "FAIL vector 36: got $got expected {170 255 24 0 34 20 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {251 26 254 22 82 116 133 241 10 119 212 235 81 138 159 246 38 29 57 0 43 255 206 21 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {63 249 138 0 172 7}
  set got [g3r 0x30 7]; if {$got ne {167 0 108 0 163 37 0}} { puts stderr "FAIL vector 37: got $got expected {167 0 108 0 163 37 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {91 252 67 28 144 14 146 251 9 241 240 27 123 31 42 1 158 5 62 255 16 0 203 18 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {152 255 9 255 252 0}
  set got [g3r 0x30 7]; if {$got ne {119 0 99 0 169 18 0}} { puts stderr "FAIL vector 38: got $got expected {119 0 99 0 169 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {93 25 190 47 66 34 138 44 184 8 224 210 172 217 185 41 59 226 20 0 30 0 13 20 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {128 0 148 6 40 255}
  set got [g3r 0x30 7]; if {$got ne {189 0 81 0 110 24 0}} { puts stderr "FAIL vector 39: got $got expected {189 0 81 0 110 24 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {14 253 82 203 57 36 95 60 199 241 57 240 10 21 113 33 89 50 112 0 36 1 180 6 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {140 0 202 255 121 0}
  set got [g3r 0x30 7]; if {$got ne {189 0 249 255 36 7 64}} { puts stderr "FAIL vector 40: got $got expected {189 0 249 255 36 7 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {28 11 115 226 199 250 41 15 85 10 200 229 230 25 160 6 151 17 164 255 123 0 21 4 64 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {18 249 16 250 185 0}
  set got [g3r 0x30 7]; if {$got ne {32 2 238 3 220 0 160}} { puts stderr "FAIL vector 41: got $got expected {32 2 238 3 220 0 160}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {231 246 59 63 226 3 57 63 209 8 151 4 0 4 125 4 72 192 58 254 179 254 176 8 0 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {179 255 216 255 169 255}
  set got [g3r 0x30 7]; if {$got ne {74 0 152 0 255 8 0}} { puts stderr "FAIL vector 42: got $got expected {74 0 152 0 255 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {63 8 117 211 54 45 90 252 39 210 127 211 93 63 40 3 142 247 77 1 69 1 20 23 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {95 0 160 255 44 0}
  set got [g3r 0x30 7]; if {$got ne {165 0 76 0 103 23 0}} { puts stderr "FAIL vector 43: got $got expected {165 0 76 0 103 23 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {102 254 31 12 46 193 19 29 30 56 22 10 254 56 183 227 23 249 113 254 3 0 191 12 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {12 0 33 0 223 255}
  set got [g3r 0x30 7]; if {$got ne {114 0 105 0 190 12 0}} { puts stderr "FAIL vector 44: got $got expected {114 0 105 0 190 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {58 227 50 4 164 242 71 253 96 224 239 251 67 242 123 253 203 28 29 0 147 254 126 1 46 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {248 255 55 0 87 0}
  set got [g3r 0x30 7]; if {$got ne {151 0 122 2 164 1 128}} { puts stderr "FAIL vector 45: got $got expected {151 0 122 2 164 1 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {104 32 190 185 48 162 74 139 191 227 217 236 69 245 37 95 10 181 106 254 22 1 79 6 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {23 0 172 255 185 255}
  set got [g3r 0x30 7]; if {$got ne {96 0 59 0 33 6 0}} { puts stderr "FAIL vector 46: got $got expected {96 0 59 0 33 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {70 0 126 15 0 28 23 0 0 228 126 15 0 32 242 255 183 255 170 0 132 0 122 16 145 3 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {63 0 107 1 226 254}
  set got [g3r 0x30 7]; if {$got ne {156 0 126 0 154 16 0}} { puts stderr "FAIL vector 47: got $got expected {156 0 126 0 154 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {187 50 72 232 251 30 174 238 198 196 5 239 246 34 20 5 162 202 188 255 104 254 132 10 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {49 0 216 255 158 255}
  set got [g3r 0x30 7]; if {$got ne {123 0 138 0 237 10 0}} { puts stderr "FAIL vector 48: got $got expected {123 0 138 0 237 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {228 20 130 233 11 9 131 244 77 236 141 233 88 21 105 11 17 235 90 1 153 1 24 2 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {82 250 26 1 223 250}
  set got [g3r 0x30 7]; if {$got ne {135 255 245 253 18 2 80}} { puts stderr "FAIL vector 49: got $got expected {135 255 245 253 18 2 80}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {19 207 26 94 133 196 240 146 130 228 56 46 81 22 242 71 118 95 250 0 86 1 123 4 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {160 251 59 251 172 249}
  set got [g3r 0x30 7]; if {$got ne {0 0 0 0 39 244 1}} { puts stderr "FAIL vector 50: got $got expected {0 0 0 0 39 244 1}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {51 252 159 169 128 85 249 141 237 228 148 223 18 42 207 174 216 175 139 0 22 254 206 15 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {112 1 135 255 126 255}
  set got [g3r 0x30 7]; if {$got ne {130 0 134 0 252 17 0}} { puts stderr "FAIL vector 51: got $got expected {130 0 134 0 252 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {215 31 234 255 209 252 53 254 16 229 210 238 94 253 70 17 49 229 84 255 17 255 219 7 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {47 255 39 255 158 254}
  set got [g3r 0x30 7]; if {$got ne {113 0 108 0 61 8 0}} { puts stderr "FAIL vector 52: got $got expected {113 0 108 0 61 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {34 238 154 250 215 135 53 63 58 152 67 251 170 153 217 192 14 18 242 255 103 0 44 19 72 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {119 255 184 255 29 0}
  set got [g3r 0x30 7]; if {$got ne {128 0 105 0 86 20 0}} { puts stderr "FAIL vector 53: got $got expected {128 0 105 0 86 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {147 14 9 28 243 250 197 20 109 249 112 23 127 19 11 242 207 234 14 255 79 0 119 11 242 3 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {22 254 139 255 250 0}
  set got [g3r 0x30 7]; if {$got ne {227 255 98 0 168 10 16}} { puts stderr "FAIL vector 54: got $got expected {227 255 98 0 168 10 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {26 251 163 200 188 31 94 249 25 32 249 54 137 192 235 0 206 247 48 0 33 255 47 7 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {45 0 188 255 35 0}
  set got [g3r 0x30 7]; if {$got ne {145 0 139 0 252 6 0}} { puts stderr "FAIL vector 55: got $got expected {145 0 139 0 252 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {230 12 102 197 189 233 133 203 86 2 114 219 72 34 159 25 106 208 217 1 24 255 121 17 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {188 255 10 0 208 255}
  set got [g3r 0x30 7]; if {$got ne {154 0 114 0 124 17 0}} { puts stderr "FAIL vector 56: got $got expected {154 0 114 0 124 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {144 238 201 61 69 103 232 204 173 90 31 193 11 147 151 203 245 12 246 0 239 254 97 7 0 4 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {79 1 194 1 161 255}
  set got [g3r 0x30 7]; if {$got ne {94 2 153 255 162 3 96}} { puts stderr "FAIL vector 57: got $got expected {94 2 153 255 162 3 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {126 2 58 212 159 46 140 230 133 212 137 216 171 58 255 238 230 236 45 0 171 255 200 14 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {165 255 161 251 129 1}
  set got [g3r 0x30 7]; if {$got ne {15 1 44 0 42 15 32}} { puts stderr "FAIL vector 58: got $got expected {15 1 44 0 42 15 32}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {42 252 41 226 230 10 200 4 155 244 124 226 104 31 23 254 211 5 146 0 207 0 248 21 91 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {75 254 6 1 168 1}
  set got [g3r 0x30 7]; if {$got ne {141 0 113 0 64 21 0}} { puts stderr "FAIL vector 59: got $got expected {141 0 113 0 64 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {182 228 100 212 18 38 228 55 30 247 228 29 235 240 254 45 223 41 57 1 125 255 191 12 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {69 249 120 1 123 254}
  set got [g3r 0x30 7]; if {$got ne {147 0 170 0 100 14 0}} { puts stderr "FAIL vector 60: got $got expected {147 0 170 0 100 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {128 233 107 0 22 196 107 24 129 58 61 247 182 54 15 230 70 235 62 1 40 254 22 20 0 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {155 255 239 1 17 1}
  set got [g3r 0x30 7]; if {$got ne {133 0 111 0 158 18 0}} { puts stderr "FAIL vector 61: got $got expected {133 0 111 0 158 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {107 240 177 194 183 9 3 229 182 15 221 55 25 200 129 9 83 226 47 254 173 254 57 1 205 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {96 255 67 255 227 0}
  set got [g3r 0x30 7]; if {$got ne {166 254 119 1 63 1 144}} { puts stderr "FAIL vector 62: got $got expected {166 254 119 1 63 1 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {163 247 200 138 193 224 156 7 60 224 33 117 237 134 26 6 133 9 107 254 31 1 10 11 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {17 1 130 255 94 1}
  set got [g3r 0x30 7]; if {$got ne {87 0 251 255 45 9 64}} { puts stderr "FAIL vector 63: got $got expected {87 0 251 255 45 9 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {173 82 97 40 128 79 31 87 132 242 63 172 1 237 232 113 231 217 165 1 83 0 230 11 239 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {70 252 24 2 206 253}
  set got [g3r 0x30 7]; if {$got ne {68 0 136 0 9 18 0}} { puts stderr "FAIL vector 64: got $got expected {68 0 136 0 9 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {220 138 132 228 147 17 199 30 159 184 131 93 46 245 136 94 184 75 148 254 155 1 140 1 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {74 0 163 255 179 255}
  set got [g3r 0x30 7]; if {$got ne {45 254 77 254 155 0 80}} { puts stderr "FAIL vector 65: got $got expected {45 254 77 254 155 0 80}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {9 243 46 15 3 25 222 251 248 227 223 14 247 28 204 2 81 13 5 255 111 1 154 15 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {210 255 6 0 72 0}
  set got [g3r 0x30 7]; if {$got ne {101 0 57 0 148 15 0}} { puts stderr "FAIL vector 66: got $got expected {101 0 57 0 148 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {175 247 100 1 34 225 175 247 176 30 160 3 195 29 247 8 99 248 29 0 27 255 59 11 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {64 0 240 255 254 255}
  set got [g3r 0x30 7]; if {$got ne {131 0 149 0 86 11 0}} { puts stderr "FAIL vector 67: got $got expected {131 0 149 0 86 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {140 224 226 5 57 0 36 250 155 224 9 2 151 0 246 1 239 31 71 1 19 1 227 22 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {157 255 191 255 245 255}
  set got [g3r 0x30 7]; if {$got ne {144 0 93 0 218 22 0}} { puts stderr "FAIL vector 68: got $got expected {144 0 93 0 218 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {243 100 151 67 71 5 226 0 40 8 173 134 54 188 194 100 72 6 162 254 215 0 163 2 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {217 0 5 0 239 254}
  set got [g3r 0x30 7]; if {$got ne {98 0 246 252 170 1 64}} { puts stderr "FAIL vector 69: got $got expected {98 0 246 252 170 1 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {104 18 131 16 80 20 67 17 3 11 104 231 82 236 26 25 110 253 118 1 42 254 227 18 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {62 251 117 1 195 253}
  set got [g3r 0x30 7]; if {$got ne {126 0 130 0 2 21 0}} { puts stderr "FAIL vector 70: got $got expected {126 0 130 0 2 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {194 0 118 194 111 238 200 255 110 238 138 61 1 192 85 255 149 255 63 255 25 254 223 11 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {12 0 65 0 88 0}
  set got [g3r 0x30 7]; if {$got ne {81 0 177 0 209 11 0}} { puts stderr "FAIL vector 71: got $got expected {81 0 177 0 209 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {60 246 221 224 14 55 99 0 173 55 143 31 192 192 38 5 177 247 168 1 155 255 26 8 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {165 1 84 255 214 1}
  set got [g3r 0x30 7]; if {$got ne {196 0 107 0 47 6 0}} { puts stderr "FAIL vector 72: got $got expected {196 0 107 0 47 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {70 8 171 28 112 244 6 230 240 12 124 13 193 16 231 5 158 26 122 0 112 254 108 18 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {29 0 247 255 22 0}
  set got [g3r 0x30 7]; if {$got ne {140 0 150 0 123 18 0}} { puts stderr "FAIL vector 73: got $got expected {140 0 150 0 123 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {132 250 165 62 236 151 12 229 201 153 229 195 141 137 92 20 127 18 96 0 192 254 26 8 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {163 0 228 1 33 255}
  set got [g3r 0x30 7]; if {$got ne {124 1 112 1 69 7 160}} { puts stderr "FAIL vector 74: got $got expected {124 1 112 1 69 7 160}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {105 222 158 35 200 214 144 4 24 50 146 39 73 54 212 17 43 227 60 1 248 0 125 4 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {215 255 84 0 63 0}
  set got [g3r 0x30 7]; if {$got ne {207 0 26 0 85 4 0}} { puts stderr "FAIL vector 75: got $got expected {207 0 26 0 85 4 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {124 39 175 44 64 23 215 30 233 1 244 199 45 216 200 45 166 235 93 254 251 254 235 8 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {73 7 73 255 138 248}
  set got [g3r 0x30 7]; if {$got ne {121 0 178 255 62 6 64}} { puts stderr "FAIL vector 76: got $got expected {121 0 178 255 62 6 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {26 19 31 27 69 201 176 210 214 223 64 224 10 215 59 48 154 9 87 1 139 1 200 1 90 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {202 255 21 0 4 0}
  set got [g3r 0x30 7]; if {$got ne {10 2 119 254 250 1 96}} { puts stderr "FAIL vector 77: got $got expected {10 2 119 254 250 1 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {46 233 210 37 181 142 227 175 155 165 246 241 106 167 2 72 225 41 223 254 218 255 210 11 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {182 255 242 255 247 255}
  set got [g3r 0x30 7]; if {$got ne {118 0 103 0 34 12 0}} { puts stderr "FAIL vector 78: got $got expected {118 0 103 0 34 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {127 239 137 20 83 58 198 13 19 60 192 238 184 195 26 8 23 236 0 255 107 255 39 12 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {173 255 16 0 75 0}
  set got [g3r 0x30 7]; if {$got ne {112 0 123 0 95 12 0}} { puts stderr "FAIL vector 79: got $got expected {112 0 123 0 95 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {142 25 122 50 235 29 114 27 224 216 145 42 221 51 214 251 187 218 161 0 143 0 249 18 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {253 255 63 0 0 0}
  set got [g3r 0x30 7]; if {$got ne {133 0 104 0 242 18 0}} { puts stderr "FAIL vector 80: got $got expected {133 0 104 0 242 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {172 11 17 213 254 209 166 41 50 226 97 38 212 208 16 219 129 22 147 254 208 0 200 10 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {33 0 24 1 149 1}
  set got [g3r 0x30 7]; if {$got ne {89 0 90 0 156 10 0}} { puts stderr "FAIL vector 81: got $got expected {89 0 90 0 156 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {221 235 143 6 3 232 7 251 47 29 39 12 94 24 96 11 167 238 96 254 240 254 13 23 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {38 0 244 255 86 0}
  set got [g3r 0x30 7]; if {$got ne {108 0 117 0 2 23 0}} { puts stderr "FAIL vector 82: got $got expected {108 0 117 0 2 23 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {121 32 62 248 154 54 57 251 187 62 193 11 14 201 245 245 63 31 24 0 215 0 160 2 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {92 1 187 0 181 0}
  set got [g3r 0x30 7]; if {$got ne {226 0 242 255 176 1 64}} { puts stderr "FAIL vector 83: got $got expected {226 0 242 255 176 1 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {74 67 210 158 140 28 242 32 104 53 40 104 57 160 25 206 226 55 5 255 179 255 157 18 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {76 0 216 255 43 0}
  set got [g3r 0x30 7]; if {$got ne {122 0 106 0 111 18 0}} { puts stderr "FAIL vector 84: got $got expected {122 0 106 0 111 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {10 222 182 35 213 40 227 212 121 11 28 210 20 223 36 204 248 17 20 255 143 1 73 22 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {100 1 156 255 103 254}
  set got [g3r 0x30 7]; if {$got ne {59 0 66 0 112 21 0}} { puts stderr "FAIL vector 85: got $got expected {59 0 66 0 112 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {195 255 156 43 215 46 255 234 50 44 191 214 139 195 122 240 38 14 14 1 25 255 170 12 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {171 4 91 248 55 7}
  set got [g3r 0x30 7]; if {$got ne {158 0 188 1 180 11 128}} { puts stderr "FAIL vector 86: got $got expected {158 0 188 1 180 11 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {155 238 69 244 214 231 138 255 89 227 62 14 37 229 23 8 103 15 254 0 183 254 39 22 154 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {86 4 91 251 114 2}
  set got [g3r 0x30 7]; if {$got ne {123 0 80 0 85 20 0}} { puts stderr "FAIL vector 87: got $got expected {123 0 80 0 85 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {168 192 3 8 100 4 218 5 52 59 102 232 252 248 11 233 172 196 39 0 189 254 199 18 26 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {225 0 156 0 109 1}
  set got [g3r 0x30 7]; if {$got ne {111 0 141 0 36 17 0}} { puts stderr "FAIL vector 88: got $got expected {111 0 141 0 36 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {195 221 209 24 10 48 84 239 16 197 144 18 112 51 107 253 255 37 41 255 23 1 77 3 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {66 255 220 0 206 254}
  set got [g3r 0x30 7]; if {$got ne {30 0 92 0 245 1 0}} { puts stderr "FAIL vector 89: got $got expected {30 0 92 0 245 1 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {220 196 64 238 43 239 55 250 91 223 190 54 59 232 28 52 144 28 227 1 234 254 47 17 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {182 255 201 255 164 255}
  set got [g3r 0x30 7]; if {$got ne {145 0 115 0 244 16 0}} { puts stderr "FAIL vector 90: got $got expected {145 0 115 0 244 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {63 1 154 18 199 194 242 255 196 194 101 237 3 192 106 0 211 254 100 254 123 254 171 10 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {218 1 156 254 34 1}
  set got [g3r 0x30 7]; if {$got ne {206 255 136 0 201 8 16}} { puts stderr "FAIL vector 91: got $got expected {206 255 136 0 201 8 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {135 227 156 14 228 255 150 14 113 28 132 1 203 0 77 1 9 224 22 254 68 0 94 19 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {157 255 83 0 84 0}
  set got [g3r 0x30 7]; if {$got ne {112 0 103 0 52 19 0}} { puts stderr "FAIL vector 92: got $got expected {112 0 103 0 52 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {186 64 61 33 147 158 112 101 254 254 13 67 134 17 9 139 188 227 137 255 76 0 137 8 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {96 248 116 0 251 1}
  set got [g3r 0x30 7]; if {$got ne {49 254 118 2 190 4 144}} { puts stderr "FAIL vector 93: got $got expected {49 254 118 2 190 4 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {171 119 55 9 119 236 172 20 5 239 159 118 67 6 242 135 185 237 80 254 123 0 201 22 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {231 3 148 251 151 251}
  set got [g3r 0x30 7]; if {$got ne {177 0 147 0 184 32 0}} { puts stderr "FAIL vector 94: got $got expected {177 0 147 0 184 32 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {95 240 59 27 59 200 46 33 69 52 56 16 115 52 12 231 30 229 171 1 39 1 81 22 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {218 255 56 0 7 0}
  set got [g3r 0x30 7]; if {$got ne {148 0 92 0 25 22 0}} { puts stderr "FAIL vector 95: got $got expected {148 0 92 0 25 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {31 201 83 232 29 233 193 244 72 55 199 225 243 30 27 234 112 204 57 254 16 255 78 3 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {161 255 76 0 196 255}
  set got [g3r 0x30 7]; if {$got ne {147 255 186 0 54 3 16}} { puts stderr "FAIL vector 96: got $got expected {147 255 186 0 54 3 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {98 63 192 100 225 24 219 82 109 224 201 172 132 193 84 60 229 170 251 254 23 254 52 6 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {79 254 68 0 71 254}
  set got [g3r 0x30 7]; if {$got ne {38 0 167 0 101 10 0}} { puts stderr "FAIL vector 97: got $got expected {38 0 167 0 101 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {18 220 42 51 81 242 248 203 209 218 151 253 31 246 198 9 121 62 91 1 204 254 150 14 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {137 252 37 252 196 5}
  set got [g3r 0x30 7]; if {$got ne {112 0 49 0 40 20 0}} { puts stderr "FAIL vector 98: got $got expected {112 0 49 0 40 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {209 63 178 4 26 1 174 253 19 17 163 61 58 4 127 194 50 17 41 1 43 0 47 23 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {13 251 74 0 228 3}
  set got [g3r 0x30 7]; if {$got ne {99 0 73 0 159 23 0}} { puts stderr "FAIL vector 99: got $got expected {99 0 73 0 159 23 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {40 236 107 57 34 20 44 198 158 231 138 12 236 18 179 241 113 59 195 0 244 0 18 12 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {191 0 180 0 172 254}
  set got [g3r 0x30 7]; if {$got ne {149 0 113 0 230 10 0}} { puts stderr "FAIL vector 100: got $got expected {149 0 113 0 230 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {253 11 146 25 110 57 90 239 233 200 1 28 159 60 209 235 85 252 115 0 9 255 213 18 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {239 248 7 254 176 254}
  set got [g3r 0x30 7]; if {$got ne {15 0 27 0 214 12 0}} { puts stderr "FAIL vector 101: got $got expected {15 0 27 0 214 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {72 233 134 60 2 153 109 52 65 99 195 46 87 107 86 220 93 211 120 255 159 255 73 6 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {193 255 74 0 176 255}
  set got [g3r 0x30 7]; if {$got ne {145 0 125 0 237 5 0}} { puts stderr "FAIL vector 102: got $got expected {145 0 125 0 237 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {9 28 56 57 0 250 134 45 4 238 59 41 45 35 171 233 108 207 88 255 24 255 6 4 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {5 6 64 255 47 249}
  set got [g3r 0x30 7]; if {$got ne {147 0 114 0 196 12 0}} { puts stderr "FAIL vector 103: got $got expected {147 0 114 0 196 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {146 58 65 242 43 234 97 246 28 194 41 13 16 232 61 247 76 197 100 0 85 255 210 18 24 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {227 0 15 1 199 0}
  set got [g3r 0x30 7]; if {$got ne {128 0 108 0 161 17 0}} { puts stderr "FAIL vector 104: got $got expected {128 0 108 0 161 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {39 54 184 225 179 15 64 225 234 199 226 253 194 14 63 250 254 193 183 255 98 1 229 14 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {111 254 214 4 253 6}
  set got [g3r 0x30 7]; if {$got ne {232 255 13 1 83 7 144}} { puts stderr "FAIL vector 105: got $got expected {232 255 13 1 83 7 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {239 15 90 53 113 224 182 245 37 226 85 200 224 194 239 18 37 1 250 254 131 1 125 7 32 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {131 4 29 254 211 253}
  set got [g3r 0x30 7]; if {$got ne {84 0 222 254 149 2 64}} { puts stderr "FAIL vector 106: got $got expected {84 0 222 254 149 2 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {23 37 200 45 3 231 47 250 40 229 49 198 43 204 198 35 154 244 32 255 164 1 206 14 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {205 255 62 0 171 255}
  set got [g3r 0x30 7]; if {$got ne {117 0 75 0 41 15 0}} { puts stderr "FAIL vector 107: got $got expected {117 0 75 0 41 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {120 104 254 22 45 198 219 49 179 36 170 104 62 37 95 142 26 22 140 1 243 0 196 10 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {46 0 215 255 255 255}
  set got [g3r 0x30 7]; if {$got ne {179 0 78 0 39 11 0}} { puts stderr "FAIL vector 108: got $got expected {179 0 78 0 39 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {152 48 179 24 137 33 201 28 83 17 135 201 231 225 114 56 11 2 192 255 117 1 130 21 155 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {65 0 19 0 214 255}
  set got [g3r 0x30 7]; if {$got ne {125 0 53 0 114 21 0}} { puts stderr "FAIL vector 109: got $got expected {125 0 53 0 114 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {97 27 81 204 251 25 253 236 28 19 12 58 93 201 115 223 211 248 156 255 142 254 101 1 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {135 0 164 252 203 255}
  set got [g3r 0x30 7]; if {$got ne {245 0 239 0 173 2 128}} { puts stderr "FAIL vector 110: got $got expected {245 0 239 0 173 2 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {52 207 238 152 202 213 172 46 235 22 20 146 33 101 176 195 93 30 104 1 221 1 109 10 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {9 0 37 0 17 0}
  set got [g3r 0x30 7]; if {$got ne {161 0 50 0 96 10 0}} { puts stderr "FAIL vector 111: got $got expected {161 0 50 0 96 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {219 3 39 200 252 224 244 243 225 29 179 200 189 62 44 9 74 247 164 255 204 1 145 13 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {254 5 118 6 89 250}
  set got [g3r 0x30 7]; if {$got ne {102 0 29 0 34 21 0}} { puts stderr "FAIL vector 112: got $got expected {102 0 29 0 34 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {202 20 180 232 1 7 222 231 22 235 16 2 20 3 96 249 216 224 159 1 39 255 158 21 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {224 255 165 255 62 0}
  set got [g3r 0x30 7]; if {$got ne {138 0 110 0 135 21 0}} { puts stderr "FAIL vector 113: got $got expected {138 0 110 0 135 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {150 251 218 62 62 11 109 2 232 244 252 62 205 63 197 4 98 254 233 255 44 1 165 9 37 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {57 0 75 0 250 255}
  set got [g3r 0x30 7]; if {$got ne {137 0 45 0 227 9 0}} { puts stderr "FAIL vector 114: got $got expected {137 0 45 0 227 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {63 215 163 225 135 145 205 33 217 108 157 213 120 109 22 211 246 227 157 254 255 255 31 8 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {23 0 180 255 188 255}
  set got [g3r 0x30 7]; if {$got ne {116 0 110 0 153 8 0}} { puts stderr "FAIL vector 115: got $got expected {116 0 110 0 153 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {229 202 247 5 200 220 198 25 180 218 211 210 68 231 85 204 139 28 180 0 182 0 247 5 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {82 0 176 255 6 0}
  set got [g3r 0x30 7]; if {$got ne {161 0 22 0 26 6 0}} { puts stderr "FAIL vector 116: got $got expected {161 0 22 0 26 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {104 59 187 8 40 22 147 243 41 62 210 8 175 235 131 243 100 59 123 0 214 1 190 2 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {16 1 113 255 169 254}
  set got [g3r 0x30 7]; if {$got ne {105 1 135 255 69 1 96}} { puts stderr "FAIL vector 117: got $got expected {105 1 135 255 69 1 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {111 10 95 157 91 70 234 246 200 69 43 99 49 135 60 242 158 254 25 254 190 255 231 8 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {240 255 197 254 192 1}
  set got [g3r 0x30 7]; if {$got ne {167 0 83 0 63 9 0}} { puts stderr "FAIL vector 118: got $got expected {167 0 83 0 63 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {124 37 139 45 214 24 211 247 114 35 88 203 199 204 171 27 148 26 14 0 47 1 31 23 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {164 255 248 255 195 255}
  set got [g3r 0x30 7]; if {$got ne {125 0 91 0 75 23 0}} { puts stderr "FAIL vector 119: got $got expected {125 0 91 0 75 23 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {232 255 24 121 230 244 20 0 230 244 232 134 102 134 230 255 239 255 48 1 62 1 38 3 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {134 254 125 255 181 254}
  set got [g3r 0x30 7]; if {$got ne {142 0 241 255 244 5 64}} { puts stderr "FAIL vector 120: got $got expected {142 0 241 255 244 5 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {9 0 141 228 142 239 14 255 144 239 112 27 4 224 117 0 44 255 199 255 163 1 95 19 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {160 255 12 0 243 255}
  set got [g3r 0x30 7]; if {$got ne {127 0 96 0 143 19 0}} { puts stderr "FAIL vector 121: got $got expected {127 0 96 0 143 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {95 17 117 200 197 106 228 135 33 241 206 11 170 7 219 148 3 199 135 254 64 1 169 14 7 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {30 0 66 0 60 0}
  set got [g3r 0x30 7]; if {$got ne {81 0 69 0 8 14 0}} { puts stderr "FAIL vector 122: got $got expected {81 0 69 0 8 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {15 18 92 16 66 235 98 22 222 3 138 22 8 14 197 228 190 246 241 254 82 255 53 14 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {243 0 110 255 80 1}
  set got [g3r 0x30 7]; if {$got ne {80 0 104 0 119 14 0}} { puts stderr "FAIL vector 123: got $got expected {80 0 104 0 119 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {35 221 114 51 179 240 18 242 181 229 86 199 43 204 119 228 133 25 241 0 161 1 187 7 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {92 0 229 1 198 1}
  set got [g3r 0x30 7]; if {$got ne {192 0 133 0 84 7 0}} { puts stderr "FAIL vector 124: got $got expected {192 0 133 0 84 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {153 21 148 228 91 202 118 41 28 48 25 248 181 43 234 223 0 34 129 255 202 0 136 4 64 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {74 7 81 251 195 2}
  set got [g3r 0x30 7]; if {$got ne {167 0 67 0 83 13 0}} { puts stderr "FAIL vector 125: got $got expected {167 0 67 0 83 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {14 253 64 76 82 161 151 0 183 94 66 76 144 121 99 1 86 253 155 255 98 255 8 3 0 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {157 255 60 0 211 255}
  set got [g3r 0x30 7]; if {$got ne {145 0 159 0 79 2 0}} { puts stderr "FAIL vector 126: got $got expected {145 0 159 0 79 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {147 252 0 28 115 57 26 34 37 208 92 25 13 54 247 31 164 243 14 1 67 254 83 6 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {174 4 146 249 104 6}
  set got [g3r 0x30 7]; if {$got ne {210 0 185 255 211 5 64}} { puts stderr "FAIL vector 127: got $got expected {210 0 185 255 211 5 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {157 233 93 223 76 50 200 251 77 203 238 219 207 59 18 240 72 16 203 255 204 0 96 14 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {95 5 230 252 54 250}
  set got [g3r 0x30 7]; if {$got ne {59 0 21 0 177 18 0}} { puts stderr "FAIL vector 128: got $got expected {59 0 21 0 177 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {34 1 52 226 161 56 90 253 145 56 209 29 17 192 33 253 196 255 67 1 141 255 150 12 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {54 255 152 1 192 1}
  set got [g3r 0x30 7]; if {$got ne {177 0 63 0 75 13 0}} { puts stderr "FAIL vector 129: got $got expected {177 0 63 0 75 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {138 3 230 21 240 232 109 7 222 232 44 235 19 225 244 252 92 248 110 0 72 254 45 1 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {103 1 22 250 125 3}
  set got [g3r 0x30 7]; if {$got ne {183 250 146 1 92 0 144}} { puts stderr "FAIL vector 130: got $got expected {183 250 146 1 92 0 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {146 23 164 57 194 14 97 43 56 250 77 209 70 215 52 27 205 214 16 1 102 1 194 3 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {55 2 72 1 27 252}
  set got [g3r 0x30 7]; if {$got ne {229 0 96 255 102 5 64}} { puts stderr "FAIL vector 131: got $got expected {229 0 96 255 102 5 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {110 1 176 60 163 150 126 0 160 150 81 195 105 134 74 0 132 254 150 254 10 1 12 21 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {67 0 39 0 182 255}
  set got [g3r 0x30 7]; if {$got ne {119 0 93 0 142 20 0}} { puts stderr "FAIL vector 132: got $got expected {119 0 93 0 142 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {201 228 131 236 141 54 205 208 134 228 163 222 148 33 149 201 80 253 127 1 62 254 108 11 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {37 4 14 251 176 254}
  set got [g3r 0x30 7]; if {$got ne {131 0 163 0 219 17 0}} { puts stderr "FAIL vector 133: got $got expected {131 0 163 0 219 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {13 33 102 209 215 28 214 234 55 20 235 56 114 205 18 217 7 251 75 254 56 0 143 16 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {212 255 217 255 72 0}
  set got [g3r 0x30 7]; if {$got ne {117 0 103 0 195 16 0}} { puts stderr "FAIL vector 134: got $got expected {117 0 103 0 195 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {165 84 160 32 250 80 200 202 177 108 214 11 203 186 82 212 241 89 102 255 111 1 246 15 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {77 249 87 253 229 2}
  set got [g3r 0x30 7]; if {$got ne {81 0 87 0 22 29 0}} { puts stderr "FAIL vector 135: got $got expected {81 0 87 0 22 29 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {177 30 136 200 57 247 65 204 46 224 38 20 45 234 111 253 228 195 37 0 27 254 0 20 106 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {97 254 14 4 18 254}
  set got [g3r 0x30 7]; if {$got ne {65 0 158 0 51 22 0}} { puts stderr "FAIL vector 136: got $got expected {65 0 158 0 51 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {57 28 179 112 25 220 130 233 225 224 159 140 225 139 107 33 159 13 34 0 204 255 24 12 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {255 255 67 0 33 0}
  set got [g3r 0x30 7]; if {$got ne {133 0 111 0 67 12 0}} { puts stderr "FAIL vector 137: got $got expected {133 0 111 0 67 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {247 102 8 238 220 193 74 13 51 120 66 243 79 63 255 3 190 103 49 255 64 0 85 3 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {120 2 138 7 113 3}
  set got [g3r 0x30 7]; if {$got ne {79 0 54 255 210 11 64}} { puts stderr "FAIL vector 138: got $got expected {79 0 54 255 210 11 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {70 216 4 216 81 30 111 206 64 25 90 224 207 7 224 212 92 209 149 255 167 255 130 10 230 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {54 0 65 0 218 255}
  set got [g3r 0x30 7]; if {$got ne {111 0 113 0 120 10 0}} { puts stderr "FAIL vector 139: got $got expected {111 0 113 0 120 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {201 207 84 227 49 225 153 3 223 43 139 209 239 41 69 219 144 224 235 1 230 1 142 22 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {67 0 85 0 226 255}
  set got [g3r 0x30 7]; if {$got ne {137 0 94 0 151 22 0}} { puts stderr "FAIL vector 140: got $got expected {137 0 94 0 151 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {22 45 215 238 15 42 161 214 245 8 1 48 62 237 255 194 55 251 70 0 67 254 59 23 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {79 250 30 254 90 4}
  set got [g3r 0x30 7]; if {$got ne {124 0 47 0 94 26 0}} { puts stderr "FAIL vector 141: got $got expected {124 0 47 0 94 26 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {141 228 100 198 219 4 116 199 223 27 6 11 246 243 112 0 37 193 189 255 238 254 83 11 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {117 4 82 7 89 250}
  set got [g3r 0x30 7]; if {$got ne {238 255 150 0 22 16 16}} { puts stderr "FAIL vector 142: got $got expected {238 255 150 0 22 16 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {154 249 235 254 84 192 9 241 57 62 114 0 229 61 239 14 135 249 79 0 219 254 27 13 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {182 255 25 0 195 255}
  set got [g3r 0x30 7]; if {$got ne {150 0 145 0 223 12 0}} { puts stderr "FAIL vector 143: got $got expected {150 0 145 0 223 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {48 240 103 194 206 248 191 38 99 240 125 48 148 207 160 7 38 41 125 0 251 0 20 15 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {46 0 46 1 100 255}
  set got [g3r 0x30 7]; if {$got ne {123 0 104 0 176 14 0}} { puts stderr "FAIL vector 144: got $got expected {123 0 104 0 176 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {93 240 135 57 74 23 209 61 79 12 25 11 127 5 52 25 110 197 54 1 137 0 40 8 153 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {208 255 61 0 246 255}
  set got [g3r 0x30 7]; if {$got ne {244 0 75 0 69 8 0}} { puts stderr "FAIL vector 145: got $got expected {244 0 75 0 69 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {228 237 83 255 62 120 184 116 174 226 106 17 229 28 3 118 4 5 68 1 233 255 128 14 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {186 1 49 255 136 1}
  set got [g3r 0x30 7]; if {$got ne {161 0 71 0 232 13 0}} { puts stderr "FAIL vector 146: got $got expected {161 0 71 0 232 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {102 27 52 15 206 55 147 51 137 21 209 224 208 229 82 58 248 252 60 0 24 254 59 10 181 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {85 1 141 255 39 1}
  set got [g3r 0x30 7]; if {$got ne {255 0 222 0 56 9 128}} { puts stderr "FAIL vector 147: got $got expected {255 0 222 0 56 9 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {184 195 233 13 102 16 21 8 108 225 164 55 237 19 122 54 11 27 82 254 177 0 111 5 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {146 1 37 255 109 255}
  set got [g3r 0x30 7]; if {$got ne {159 255 55 0 243 4 16}} { puts stderr "FAIL vector 148: got $got expected {159 255 55 0 243 4 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {93 24 87 16 200 12 7 10 252 7 174 226 215 237 84 26 245 0 75 254 11 0 37 13 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {177 253 115 6 251 255}
  set got [g3r 0x30 7]; if {$got ne {121 0 103 0 115 16 0}} { puts stderr "FAIL vector 149: got $got expected {121 0 103 0 115 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {159 249 117 218 144 204 245 249 210 51 238 218 101 63 42 1 74 247 85 254 78 254 67 12 64 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {14 253 73 7 14 0}
  set got [g3r 0x30 7]; if {$got ne {192 255 212 255 120 9 80}} { puts stderr "FAIL vector 150: got $got expected {192 255 212 255 120 9 80}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {6 6 52 52 120 219 51 20 162 219 94 207 146 195 12 249 26 236 40 0 91 254 164 10 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {181 0 252 0 192 0}
  set got [g3r 0x30 7]; if {$got ne {139 0 156 0 162 9 0}} { puts stderr "FAIL vector 151: got $got expected {139 0 156 0 162 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {199 21 61 238 177 240 0 233 196 235 193 246 116 251 76 17 119 229 3 0 88 255 170 14 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {243 0 220 0 144 254}
  set got [g3r 0x30 7]; if {$got ne {131 0 114 0 108 15 0}} { puts stderr "FAIL vector 152: got $got expected {131 0 114 0 108 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {138 18 239 12 32 196 43 8 122 61 207 15 181 60 199 243 40 16 116 254 216 1 149 1 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {157 255 113 254 53 1}
  set got [g3r 0x30 7]; if {$got ne {21 253 195 255 209 1 80}} { puts stderr "FAIL vector 153: got $got expected {21 253 195 255 209 1 80}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {150 244 225 12 251 26 58 27 105 16 175 3 166 243 68 24 49 239 128 254 251 0 79 13 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {201 255 174 255 18 0}
  set got [g3r 0x30 7]; if {$got ne {92 0 87 0 53 13 0}} { puts stderr "FAIL vector 154: got $got expected {92 0 87 0 53 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {96 105 173 60 12 255 77 23 78 217 230 112 8 56 251 157 216 210 88 0 0 1 227 15 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {21 255 79 0 78 1}
  set got [g3r 0x30 7]; if {$got ne {107 0 42 0 176 13 0}} { puts stderr "FAIL vector 155: got $got expected {107 0 42 0 176 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {247 192 84 10 246 3 70 252 151 214 168 48 106 10 178 47 99 41 83 255 110 254 233 17 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {20 0 224 254 212 0}
  set got [g3r 0x30 7]; if {$got ne {116 0 109 0 158 17 0}} { puts stderr "FAIL vector 156: got $got expected {116 0 109 0 158 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {221 211 253 254 170 209 115 22 142 199 218 235 116 215 218 225 72 39 29 254 252 0 83 13 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {192 0 13 1 50 255}
  set got [g3r 0x30 7]; if {$got ne {79 0 91 0 220 11 0}} { puts stderr "FAIL vector 157: got $got expected {79 0 91 0 220 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {27 248 31 254 132 192 107 51 93 37 128 248 72 37 19 204 230 252 128 255 201 254 39 2 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {253 255 168 255 92 255}
  set got [g3r 0x30 7]; if {$got ne {135 0 176 0 116 2 0}} { puts stderr "FAIL vector 158: got $got expected {135 0 176 0 116 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {169 247 177 29 120 247 38 225 137 247 179 0 101 254 104 8 214 30 89 254 98 0 218 10 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {83 0 90 0 33 0}
  set got [g3r 0x30 7]; if {$got ne {110 0 104 0 243 10 0}} { puts stderr "FAIL vector 159: got $got expected {110 0 104 0 243 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {120 23 64 250 189 196 122 58 58 14 199 21 56 11 222 193 121 10 176 255 216 0 177 7 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {6 254 101 2 6 252}
  set got [g3r 0x30 7]; if {$got ne {199 0 158 0 94 4 0}} { puts stderr "FAIL vector 160: got $got expected {199 0 158 0 94 4 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {226 197 66 242 3 23 188 17 22 195 106 8 24 20 5 14 32 59 30 0 134 1 145 13 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {31 4 74 2 207 3}
  set got [g3r 0x30 7]; if {$got ne {110 0 100 0 225 18 0}} { puts stderr "FAIL vector 161: got $got expected {110 0 100 0 225 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {27 246 72 246 215 28 185 235 126 235 34 242 177 22 112 233 47 0 187 0 117 0 35 12 115 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {195 2 200 253 82 248}
  set got [g3r 0x30 7]; if {$got ne {53 0 54 0 224 13 0}} { puts stderr "FAIL vector 162: got $got expected {53 0 54 0 224 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {188 51 222 20 161 224 180 228 7 240 92 200 7 230 91 58 253 251 180 254 224 254 167 15 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {60 2 35 7 66 251}
  set got [g3r 0x30 7]; if {$got ne {204 0 103 0 140 21 0}} { puts stderr "FAIL vector 163: got $got expected {204 0 103 0 140 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {179 0 150 61 153 238 40 248 91 17 26 61 132 63 119 1 188 7 168 254 30 0 198 9 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {68 0 71 254 32 255}
  set got [g3r 0x30 7]; if {$got ne {93 0 121 0 228 9 0}} { puts stderr "FAIL vector 164: got $got expected {93 0 121 0 228 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {209 232 73 212 152 40 93 238 107 219 137 206 253 56 230 226 52 1 168 1 233 254 169 17 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {97 0 24 0 200 255}
  set got [g3r 0x30 7]; if {$got ne {165 0 136 0 243 17 0}} { puts stderr "FAIL vector 165: got $got expected {165 0 136 0 243 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {90 28 135 12 13 248 45 243 16 12 71 229 137 248 221 26 181 15 172 1 21 1 222 2 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {208 255 73 0 195 255}
  set got [g3r 0x30 7]; if {$got ne {200 0 51 0 243 2 0}} { puts stderr "FAIL vector 166: got $got expected {200 0 51 0 243 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {87 254 205 196 204 149 6 253 215 149 57 59 115 134 105 3 0 0 101 0 133 255 10 6 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {143 254 68 1 79 1}
  set got [g3r 0x30 7]; if {$got ne {86 0 124 0 216 8 0}} { puts stderr "FAIL vector 167: got $got expected {86 0 124 0 216 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {16 218 177 207 7 238 164 204 137 33 68 18 161 251 64 25 91 197 13 254 24 255 225 18 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {163 255 189 248 140 7}
  set got [g3r 0x30 7]; if {$got ne {162 0 153 0 31 9 0}} { puts stderr "FAIL vector 168: got $got expected {162 0 153 0 31 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {153 46 216 3 179 43 226 247 26 194 26 14 29 43 49 240 107 211 156 255 51 254 220 2 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {22 5 153 5 185 7}
  set got [g3r 0x30 7]; if {$got ne {0 0 0 0 133 255 1}} { puts stderr "FAIL vector 169: got $got expected {0 0 0 0 133 255 1}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {255 255 164 224 95 6 254 255 161 249 164 224 0 32 254 255 255 255 134 254 133 254 53 7 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {175 255 230 0 67 255}
  set got [g3r 0x30 7]; if {$got ne {56 0 149 0 12 7 0}} { puts stderr "FAIL vector 170: got $got expected {56 0 149 0 12 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {92 219 16 232 78 209 184 32 14 201 126 2 250 214 142 233 178 43 40 254 75 1 248 5 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {91 0 216 255 236 255}
  set got [g3r 0x30 7]; if {$got ne {64 0 53 0 190 5 0}} { puts stderr "FAIL vector 171: got $got expected {64 0 53 0 190 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {121 140 203 221 145 239 172 9 96 24 67 137 178 36 227 141 144 235 93 254 29 255 18 1 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {240 255 158 255 81 0}
  set got [g3r 0x30 7]; if {$got ne {106 255 173 1 157 1 144}} { puts stderr "FAIL vector 172: got $got expected {106 255 173 1 157 1 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {144 53 168 244 37 33 241 32 182 251 76 201 234 11 215 62 64 2 127 0 93 0 199 2 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {95 4 37 3 172 1}
  set got [g3r 0x30 7]; if {$got ne {255 0 79 0 188 6 0}} { puts stderr "FAIL vector 173: got $got expected {255 0 79 0 188 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {193 196 160 241 202 150 231 250 186 120 95 242 17 106 197 253 147 196 248 254 73 1 2 8 27 3 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {157 255 243 255 77 0}
  set got [g3r 0x30 7]; if {$got ne {254 255 233 255 22 7 80}} { puts stderr "FAIL vector 174: got $got expected {254 255 233 255 22 7 80}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {238 8 181 55 55 30 232 248 51 31 146 200 6 193 99 4 135 10 103 255 38 255 122 10 51 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {215 255 65 250 68 252}
  set got [g3r 0x30 7]; if {$got ne {89 0 108 0 160 9 0}} { puts stderr "FAIL vector 175: got $got expected {89 0 108 0 160 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {158 1 100 219 242 115 25 109 163 51 200 14 81 202 212 103 136 33 65 255 90 1 65 12 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {50 0 75 0 62 0}
  set got [g3r 0x30 7]; if {$got ne {109 0 27 0 177 12 0}} { puts stderr "FAIL vector 176: got $got expected {109 0 27 0 177 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {243 76 148 222 250 167 252 93 34 34 51 69 176 5 45 144 110 47 110 0 174 0 16 2 64 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {121 2 198 248 167 251}
  set got [g3r 0x30 7]; if {$got ne {232 1 222 0 175 11 160}} { puts stderr "FAIL vector 177: got $got expected {232 1 222 0 175 11 160}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {135 244 46 226 198 1 138 8 232 250 150 225 160 28 145 245 201 9 239 0 215 1 125 19 146 3 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {126 254 17 254 128 0}
  set got [g3r 0x30 7]; if {$got ne {228 0 33 0 52 19 0}} { puts stderr "FAIL vector 178: got $got expected {228 0 33 0 52 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {24 241 188 98 102 69 59 120 52 18 238 255 142 245 156 68 38 156 155 254 214 1 247 15 7 3 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {20 0 88 0 68 0}
  set got [g3r 0x30 7]; if {$got ne {99 0 5 0 231 15 0}} { puts stderr "FAIL vector 179: got $got expected {99 0 5 0 231 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {213 238 222 202 186 224 15 252 140 224 153 55 121 194 215 16 42 5 185 0 251 255 27 9 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {59 249 15 254 239 255}
  set got [g3r 0x30 7]; if {$got ne {181 0 90 0 24 15 0}} { puts stderr "FAIL vector 180: got $got expected {181 0 90 0 24 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {87 115 159 35 90 241 134 217 123 104 29 207 68 254 2 51 95 110 41 255 145 1 71 23 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {27 0 29 0 37 0}
  set got [g3r 0x30 7]; if {$got ne {122 0 89 0 157 23 0}} { puts stderr "FAIL vector 181: got $got expected {122 0 89 0 157 23 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {224 35 208 139 202 255 196 202 195 239 226 147 70 103 254 31 89 200 99 1 130 0 182 10 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {73 3 96 1 158 5}
  set got [g3r 0x30 7]; if {$got ne {158 0 117 2 208 11 128}} { puts stderr "FAIL vector 182: got $got expected {158 0 117 2 208 11 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {194 171 31 28 16 83 185 171 224 5 138 168 195 231 216 137 108 15 127 254 224 255 161 3 0 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {14 0 190 255 223 255}
  set got [g3r 0x30 7]; if {$got ne {11 0 108 0 13 4 0}} { puts stderr "FAIL vector 183: got $got expected {11 0 108 0 13 4 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {159 255 68 51 177 217 95 0 177 217 188 204 1 192 121 255 238 255 37 254 164 0 37 22 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {2 0 76 0 75 0}
  set got [g3r 0x30 7]; if {$got ne {113 0 105 0 34 22 0}} { puts stderr "FAIL vector 184: got $got expected {113 0 105 0 34 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {206 29 231 219 59 112 253 60 201 103 47 17 28 155 20 52 139 43 51 255 193 1 110 7 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {89 254 4 0 215 255}
  set got [g3r 0x30 7]; if {$got ne {92 0 103 0 240 9 0}} { puts stderr "FAIL vector 185: got $got expected {92 0 103 0 240 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {195 11 212 253 82 226 26 9 166 30 93 1 85 28 15 247 226 11 250 0 22 254 206 18 128 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {96 0 113 249 250 2}
  set got [g3r 0x30 7]; if {$got ne {128 0 136 0 112 20 0}} { puts stderr "FAIL vector 186: got $got expected {128 0 136 0 112 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {134 249 132 2 60 31 1 252 76 224 185 1 21 31 115 252 188 6 106 0 210 254 186 17 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {164 255 59 0 91 0}
  set got [g3r 0x30 7]; if {$got ne {137 0 124 0 147 17 0}} { puts stderr "FAIL vector 187: got $got expected {137 0 124 0 147 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {247 10 112 5 111 226 16 7 241 224 233 252 199 226 137 250 41 244 93 254 228 0 127 10 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {142 253 219 4 100 2}
  set got [g3r 0x30 7]; if {$got ne {96 0 128 0 193 10 0}} { puts stderr "FAIL vector 188: got $got expected {96 0 128 0 193 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {213 228 68 201 248 236 107 0 214 20 125 195 242 57 48 230 131 247 117 254 247 0 172 19 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {67 0 82 0 241 255}
  set got [g3r 0x30 7]; if {$got ne {98 0 88 0 201 19 0}} { puts stderr "FAIL vector 189: got $got expected {98 0 88 0 201 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {32 21 127 208 173 218 42 54 104 32 106 245 193 26 232 227 231 50 99 0 41 254 103 17 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {81 0 255 0 32 255}
  set got [g3r 0x30 7]; if {$got ne {136 0 134 0 102 16 0}} { puts stderr "FAIL vector 190: got $got expected {136 0 134 0 102 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {93 62 170 241 25 1 154 242 74 196 67 237 57 5 8 18 209 194 37 1 159 254 92 1 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {194 7 40 7 217 254}
  set got [g3r 0x30 7]; if {$got ne {49 1 84 1 28 5 160}} { puts stderr "FAIL vector 191: got $got expected {49 1 84 1 28 5 160}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {127 73 46 250 77 159 139 88 72 53 23 64 77 39 217 146 113 36 124 0 118 255 100 8 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {129 0 54 252 1 6}
  set got [g3r 0x30 7]; if {$got ne {76 0 86 0 148 18 0}} { puts stderr "FAIL vector 192: got $got expected {76 0 86 0 148 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {7 77 225 70 225 61 91 166 148 79 111 20 106 227 112 197 170 102 122 1 212 1 93 21 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {79 254 182 1 65 0}
  set got [g3r 0x30 7]; if {$got ne {152 0 9 0 245 20 0}} { puts stderr "FAIL vector 193: got $got expected {152 0 9 0 245 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {13 118 229 248 75 28 251 227 147 195 189 101 29 8 183 150 180 195 27 0 79 254 108 19 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {37 254 170 1 30 0}
  set got [g3r 0x30 7]; if {$got ne {88 0 132 0 86 16 0}} { puts stderr "FAIL vector 194: got $got expected {88 0 132 0 86 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {6 8 54 44 109 210 255 254 40 210 90 211 131 192 80 6 243 250 9 255 113 1 95 8 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {66 5 89 6 135 4}
  set got [g3r 0x30 7]; if {$got ne {175 0 206 1 108 3 128}} { puts stderr "FAIL vector 195: got $got expected {175 0 206 1 108 3 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {87 1 85 228 5 16 164 226 73 5 148 11 88 243 209 240 214 230 128 255 157 1 40 10 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {60 0 6 0 75 0}
  set got [g3r 0x30 7]; if {$got ne {106 0 27 0 253 9 0}} { puts stderr "FAIL vector 196: got $got expected {106 0 27 0 253 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {4 197 86 231 22 253 33 19 172 215 34 210 215 15 219 212 138 44 196 255 202 255 86 15 14 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {159 255 73 0 225 255}
  set got [g3r 0x30 7]; if {$got ne {128 0 113 0 247 14 0}} { puts stderr "FAIL vector 197: got $got expected {128 0 113 0 247 14 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {103 2 163 250 69 192 230 198 25 227 72 0 50 227 217 56 33 250 63 1 140 254 158 19 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {201 3 243 0 247 252}
  set got [g3r 0x30 7]; if {$got ne {157 0 141 0 9 19 0}} { puts stderr "FAIL vector 198: got $got expected {157 0 141 0 9 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {84 216 105 12 86 207 3 25 169 58 146 250 141 43 158 233 202 214 37 255 143 1 241 6 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {233 255 3 0 205 255}
  set got [g3r 0x30 7]; if {$got ne {81 0 249 255 1 7 64}} { puts stderr "FAIL vector 199: got $got expected {81 0 249 255 1 7 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {228 242 234 229 12 199 191 247 102 58 39 231 25 62 66 2 172 240 234 254 253 0 64 21 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {40 0 168 255 73 0}
  set got [g3r 0x30 7]; if {$got ne {110 0 98 0 82 21 0}} { puts stderr "FAIL vector 200: got $got expected {110 0 98 0 82 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {132 15 6 228 81 255 120 228 154 240 96 5 248 250 251 253 118 224 93 0 97 255 165 2 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {26 0 185 255 27 0}
  set got [g3r 0x30 7]; if {$got ne {190 0 178 0 151 2 0}} { puts stderr "FAIL vector 201: got $got expected {190 0 178 0 151 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {112 42 183 36 198 30 76 249 66 45 63 211 144 208 116 26 219 33 8 255 14 0 218 4 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {148 7 6 5 191 7}
  set got [g3r 0x30 7]; if {$got ne {250 1 198 0 104 5 32}} { puts stderr "FAIL vector 202: got $got expected {250 1 198 0 104 5 32}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {218 94 204 215 102 191 19 203 80 39 211 153 170 54 210 107 42 13 236 254 217 254 84 17 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {167 255 184 255 202 255}
  set got [g3r 0x30 7]; if {$got ne {91 0 127 0 131 16 0}} { puts stderr "FAIL vector 203: got $got expected {91 0 127 0 131 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {165 239 169 235 112 58 157 248 167 60 12 19 145 194 31 254 40 238 153 1 156 1 114 14 147 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {164 0 58 3 232 0}
  set got [g3r 0x30 7]; if {$got ne {164 0 217 255 123 13 64}} { puts stderr "FAIL vector 204: got $got expected {164 0 217 255 123 13 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {73 188 252 91 183 41 210 243 181 198 144 106 68 100 42 55 30 41 231 254 39 255 165 3 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {202 255 92 0 207 255}
  set got [g3r 0x30 7]; if {$got ne {58 0 62 1 128 3 128}} { puts stderr "FAIL vector 205: got $got expected {58 0 62 1 128 3 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {237 253 143 31 222 4 216 24 169 4 96 236 240 235 130 2 51 231 109 254 22 254 250 19 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {117 3 23 252 151 3}
  set got [g3r 0x30 7]; if {$got ne {67 0 142 0 89 17 0}} { puts stderr "FAIL vector 206: got $got expected {67 0 142 0 89 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {76 234 204 51 177 30 78 11 118 227 40 56 35 59 119 24 136 0 211 1 244 0 81 6 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {127 254 235 255 179 254}
  set got [g3r 0x30 7]; if {$got ne {171 0 116 0 226 4 0}} { puts stderr "FAIL vector 207: got $got expected {171 0 116 0 226 4 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {49 192 83 251 168 1 32 2 132 249 163 63 133 251 128 63 159 6 81 1 231 1 129 5 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {104 255 36 255 73 254}
  set got [g3r 0x30 7]; if {$got ne {182 0 99 0 131 4 0}} { puts stderr "FAIL vector 208: got $got expected {182 0 99 0 131 4 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {140 216 107 39 155 224 122 46 223 43 173 252 121 19 39 231 84 200 184 0 237 255 123 16 227 3 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {174 0 54 0 174 255}
  set got [g3r 0x30 7]; if {$got ne {162 0 72 0 226 16 0}} { puts stderr "FAIL vector 209: got $got expected {162 0 72 0 226 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {134 6 206 195 187 20 96 249 22 20 104 60 174 192 178 247 208 251 119 1 207 1 170 10 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {93 252 199 2 115 3}
  set got [g3r 0x30 7]; if {$got ne {125 0 47 0 173 13 0}} { puts stderr "FAIL vector 210: got $got expected {125 0 47 0 173 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {244 255 122 34 235 53 101 246 78 53 232 221 186 192 226 247 35 5 255 0 114 1 221 14 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {156 255 35 0 31 0}
  set got [g3r 0x30 7]; if {$got ne {137 0 93 0 61 15 0}} { puts stderr "FAIL vector 211: got $got expected {137 0 93 0 61 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {91 230 50 204 135 228 61 58 0 230 170 250 41 249 221 228 143 57 75 255 251 255 123 9 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {115 254 250 255 87 1}
  set got [g3r 0x30 7]; if {$got ne {98 0 178 0 220 10 0}} { puts stderr "FAIL vector 212: got $got expected {98 0 178 0 220 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {220 205 15 106 0 32 9 41 39 241 128 113 230 102 154 57 85 226 202 255 158 0 246 1 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {242 255 21 0 159 255}
  set got [g3r 0x30 7]; if {$got ne {102 0 119 0 31 2 0}} { puts stderr "FAIL vector 213: got $got expected {102 0 119 0 31 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {160 10 185 59 153 235 66 241 59 238 79 196 162 194 156 14 206 10 115 254 193 254 34 5 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {57 250 5 249 155 4}
  set got [g3r 0x30 7]; if {$got ne {112 255 165 0 219 9 16}} { puts stderr "FAIL vector 214: got $got expected {112 255 165 0 219 9 16}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {120 57 194 5 145 27 58 11 220 193 147 245 212 25 51 14 49 199 180 0 69 255 205 7 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {23 0 214 255 70 0}
  set got [g3r 0x30 7]; if {$got ne {150 0 121 0 142 7 0}} { puts stderr "FAIL vector 215: got $got expected {150 0 121 0 142 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {8 229 137 57 163 7 142 246 88 243 5 62 68 57 2 25 211 13 86 255 31 0 112 12 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {143 7 118 4 54 6}
  set got [g3r 0x30 7]; if {$got ne {148 0 11 0 73 22 0}} { puts stderr "FAIL vector 216: got $got expected {148 0 11 0 73 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {46 0 95 220 213 202 79 0 43 53 96 220 0 64 216 255 82 0 37 0 114 255 228 7 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {193 255 129 254 16 254}
  set got [g3r 0x30 7]; if {$got ne {214 0 130 0 163 7 0}} { puts stderr "FAIL vector 217: got $got expected {214 0 130 0 163 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {59 25 220 118 70 251 85 192 147 17 25 102 123 100 74 237 225 65 189 0 193 255 4 23 10 3 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {218 254 22 1 237 1}
  set got [g3r 0x30 7]; if {$got ne {201 0 217 255 224 22 64}} { puts stderr "FAIL vector 218: got $got expected {201 0 217 255 224 22 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {139 29 32 55 147 13 33 204 110 32 50 237 237 232 173 253 166 59 97 254 52 1 99 15 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {68 0 247 255 64 0}
  set got [g3r 0x30 7]; if {$got ne {110 0 95 0 134 15 0}} { puts stderr "FAIL vector 219: got $got expected {110 0 95 0 134 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {189 14 160 17 70 22 94 243 139 26 91 243 143 230 8 253 47 19 166 0 38 255 11 16 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {89 254 178 0 46 255}
  set got [g3r 0x30 7]; if {$got ne {130 0 107 0 107 16 0}} { puts stderr "FAIL vector 220: got $got expected {130 0 107 0 107 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {167 22 84 80 144 167 102 207 248 179 126 174 220 146 135 50 241 17 243 255 91 254 133 12 161 3 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {178 255 163 255 194 255}
  set got [g3r 0x30 7]; if {$got ne {108 0 155 0 175 12 0}} { puts stderr "FAIL vector 221: got $got expected {108 0 155 0 175 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {85 41 137 222 101 220 37 212 8 210 75 248 116 234 97 29 98 203 106 0 69 0 218 16 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {121 2 0 4 95 252}
  set got [g3r 0x30 7]; if {$got ne {157 0 165 0 214 20 0}} { puts stderr "FAIL vector 222: got $got expected {157 0 165 0 214 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {166 3 28 50 166 39 198 217 228 225 146 41 51 51 243 229 55 28 136 255 165 0 202 11 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {175 5 76 255 81 255}
  set got [g3r 0x30 7]; if {$got ne {115 0 139 0 82 16 0}} { puts stderr "FAIL vector 223: got $got expected {115 0 139 0 82 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {109 229 38 23 147 202 135 5 139 198 91 228 10 198 232 239 219 21 74 255 56 255 34 6 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {146 254 235 1 106 254}
  set got [g3r 0x30 7]; if {$got ne {23 1 5 1 103 6 160}} { puts stderr "FAIL vector 224: got $got expected {23 1 5 1 103 6 160}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {179 31 98 117 215 1 243 92 18 232 86 181 74 184 223 20 10 160 191 255 138 255 84 8 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {50 1 32 1 90 254}
  set got [g3r 0x30 7]; if {$got ne {250 0 218 255 211 9 64}} { puts stderr "FAIL vector 225: got $got expected {250 0 218 255 211 9 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {37 212 152 42 16 237 150 24 58 43 74 40 155 39 85 20 5 210 189 1 71 254 53 20 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {121 2 155 7 152 254}
  set got [g3r 0x30 7]; if {$got ne {170 0 80 0 41 25 0}} { puts stderr "FAIL vector 226: got $got expected {170 0 80 0 41 25 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {174 40 82 207 113 8 68 33 19 35 242 41 120 219 186 233 153 47 156 0 235 255 219 16 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {73 0 211 255 245 255}
  set got [g3r 0x30 7]; if {$got ne {142 0 106 0 184 16 0}} { puts stderr "FAIL vector 227: got $got expected {142 0 106 0 184 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {198 33 101 188 68 95 97 104 254 61 254 6 140 203 213 79 64 75 130 0 142 1 15 2 0 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {20 0 82 0 55 0}
  set got [g3r 0x30 7]; if {$got ne {179 0 167 255 165 2 64}} { puts stderr "FAIL vector 228: got $got expected {179 0 167 255 165 2 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {153 224 222 205 109 24 85 229 30 38 244 43 5 207 99 11 105 216 203 0 56 254 224 13 41 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {189 255 170 1 212 0}
  set got [g3r 0x30 7]; if {$got ne {127 0 108 0 219 13 0}} { puts stderr "FAIL vector 229: got $got expected {127 0 108 0 219 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {195 2 73 7 122 192 39 255 109 192 172 248 17 192 41 1 90 253 120 255 31 0 169 22 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {112 1 186 0 37 1}
  set got [g3r 0x30 7]; if {$got ne {92 0 124 0 48 21 0}} { puts stderr "FAIL vector 230: got $got expected {92 0 124 0 48 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {69 27 101 252 91 16 45 247 119 23 227 19 196 241 139 234 0 19 178 254 114 1 174 5 89 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {98 0 34 0 51 0}
  set got [g3r 0x30 7]; if {$got ne {10 0 202 255 155 5 64}} { puts stderr "FAIL vector 231: got $got expected {10 0 202 255 155 5 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {149 8 19 193 22 248 98 217 123 244 184 49 177 205 28 254 124 216 31 1 97 255 100 20 116 3 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {14 2 178 253 25 3}
  set got [g3r 0x30 7]; if {$got ne {43 1 57 0 238 16 32}} { puts stderr "FAIL vector 232: got $got expected {43 1 57 0 238 16 32}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {167 253 144 228 198 57 19 198 107 25 184 9 228 228 17 204 60 230 209 1 103 0 202 16 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {29 254 67 255 141 255}
  set got [g3r 0x30 7]; if {$got ne {177 0 58 0 94 18 0}} { puts stderr "FAIL vector 233: got $got expected {177 0 58 0 94 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {103 221 130 48 163 232 142 231 27 217 112 211 7 208 213 240 142 39 204 1 128 255 8 6 66 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {161 254 73 0 112 254}
  set got [g3r 0x30 7]; if {$got ne {164 0 96 0 6 6 0}} { puts stderr "FAIL vector 234: got $got expected {164 0 96 0 6 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {116 53 39 23 125 229 7 236 165 59 208 11 251 28 104 254 10 57 131 1 98 1 84 15 248 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {214 255 165 255 50 0}
  set got [g3r 0x30 7]; if {$got ne {185 0 51 0 111 15 0}} { puts stderr "FAIL vector 235: got $got expected {185 0 51 0 111 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {37 50 113 200 215 95 238 248 98 103 161 63 114 145 49 224 103 39 131 255 231 1 26 11 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {194 1 210 255 161 1}
  set got [g3r 0x30 7]; if {$got ne {249 0 0 0 40 9 0}} { puts stderr "FAIL vector 236: got $got expected {249 0 0 0 40 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {229 22 216 90 134 77 168 22 51 74 93 162 190 138 19 32 11 253 146 255 231 254 218 15 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {220 255 187 255 188 255}
  set got [g3r 0x30 7]; if {$got ne {105 0 127 0 252 15 0}} { puts stderr "FAIL vector 237: got $got expected {105 0 127 0 252 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {166 249 133 41 74 48 239 1 162 48 113 214 88 192 86 253 235 249 246 0 251 254 188 10 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {66 0 244 255 165 255}
  set got [g3r 0x30 7]; if {$got ne {147 0 130 0 131 10 0}} { puts stderr "FAIL vector 238: got $got expected {147 0 130 0 131 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {180 243 197 14 244 194 47 234 170 196 10 246 26 197 229 18 111 16 113 0 60 255 234 11 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {225 1 176 1 52 0}
  set got [g3r 0x30 7]; if {$got ne {141 0 249 0 188 10 128}} { puts stderr "FAIL vector 239: got $got expected {141 0 249 0 188 10 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {11 61 159 225 175 100 209 171 170 55 213 67 247 192 62 152 233 6 140 0 62 254 251 7 174 3 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {49 0 8 0 212 255}
  set got [g3r 0x30 7]; if {$got ne {181 0 114 1 185 7 128}} { puts stderr "FAIL vector 240: got $got expected {181 0 114 1 185 7 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {77 252 158 3 131 134 117 138 209 30 127 4 236 30 147 117 143 2 163 0 101 0 97 6 64 1 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {47 1 37 0 7 1}
  set got [g3r 0x30 7]; if {$got ne {68 0 178 0 65 7 0}} { puts stderr "FAIL vector 241: got $got expected {68 0 178 0 65 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {28 163 211 189 45 42 224 75 150 163 30 22 4 20 54 43 227 111 167 0 234 254 78 10 44 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {210 1 153 254 116 1}
  set got [g3r 0x30 7]; if {$got ne {146 0 202 255 119 12 64}} { puts stderr "FAIL vector 242: got $got expected {146 0 202 255 119 12 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {84 237 174 218 134 48 117 224 100 218 239 214 118 52 26 220 148 248 22 254 173 0 199 16 173 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {17 0 240 255 37 0}
  set got [g3r 0x30 7]; if {$got ne {56 0 83 0 217 16 0}} { puts stderr "FAIL vector 243: got $got expected {56 0 83 0 217 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {180 11 118 227 122 247 26 239 25 242 89 23 122 231 246 251 216 235 105 0 168 1 155 5 136 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {63 0 212 255 244 255}
  set got [g3r 0x30 7]; if {$got ne {141 0 67 0 137 5 0}} { puts stderr "FAIL vector 244: got $got expected {141 0 67 0 137 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {187 5 220 233 58 196 32 198 88 23 206 241 183 26 83 55 17 238 21 254 2 255 69 11 252 3 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {55 255 109 254 192 1}
  set got [g3r 0x30 7]; if {$got ne {39 255 245 0 23 9 144}} { puts stderr "FAIL vector 245: got $got expected {39 255 245 0 23 9 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {42 7 224 27 254 13 79 21 37 241 176 18 198 22 34 5 29 234 17 0 224 0 198 7 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {39 3 42 0 71 6}
  set got [g3r 0x30 7]; if {$got ne {163 0 36 0 194 6 0}} { puts stderr "FAIL vector 246: got $got expected {163 0 36 0 194 6 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {95 216 179 215 251 225 59 6 32 214 255 47 34 206 204 26 218 29 125 255 5 1 187 2 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {9 0 165 255 249 255}
  set got [g3r 0x30 7]; if {$got ne {114 0 44 0 138 2 0}} { puts stderr "FAIL vector 247: got $got expected {114 0 44 0 138 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {236 197 1 246 9 231 217 231 68 249 226 58 44 244 219 62 87 2 156 255 83 1 219 10 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {158 1 208 255 172 1}
  set got [g3r 0x30 7]; if {$got ne {83 0 65 0 110 10 0}} { puts stderr "FAIL vector 248: got $got expected {83 0 65 0 110 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {81 255 69 195 47 20 89 4 209 235 108 195 217 63 186 0 88 4 103 254 223 0 109 22 0 2 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {212 255 86 0 158 255}
  set got [g3r 0x30 7]; if {$got ne {82 0 81 0 59 22 0}} { puts stderr "FAIL vector 249: got $got expected {82 0 81 0 59 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {23 14 223 212 47 143 124 230 245 109 199 210 14 118 234 28 177 3 98 254 96 0 156 14 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {167 255 220 255 27 0}
  set got [g3r 0x30 7]; if {$got ne {87 0 102 0 233 13 0}} { puts stderr "FAIL vector 250: got $got expected {87 0 102 0 233 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {16 4 226 102 178 64 141 244 226 191 176 102 254 120 123 246 139 7 203 0 198 255 241 12 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {95 254 28 1 228 255}
  set got [g3r 0x30 7]; if {$got ne {159 0 122 0 175 9 0}} { puts stderr "FAIL vector 251: got $got expected {159 0 122 0 175 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {205 247 109 255 120 63 141 3 25 192 225 255 96 63 130 3 55 8 221 1 248 0 187 1 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {189 255 241 255 1 0}
  set got [g3r 0x30 7]; if {$got ne {203 1 186 255 119 1 96}} { puts stderr "FAIL vector 252: got $got expected {203 1 186 255 119 1 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {162 81 115 53 144 72 131 48 115 56 216 159 12 180 129 93 147 16 105 0 46 254 155 14 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {75 1 123 250 93 254}
  set got [g3r 0x30 7]; if {$got ne {5 0 196 0 149 4 0}} { puts stderr "FAIL vector 253: got $got expected {5 0 196 0 149 4 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {250 29 230 0 41 11 48 245 11 250 134 29 233 2 146 224 185 250 45 1 14 1 174 14 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {210 254 176 254 203 254}
  set got [g3r 0x30 7]; if {$got ne {132 0 96 0 94 15 0}} { puts stderr "FAIL vector 254: got $got expected {132 0 96 0 94 15 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {23 213 165 254 118 47 244 11 199 193 7 9 244 45 235 14 249 41 135 1 225 255 87 22 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {19 254 227 253 239 249}
  set got [g3r 0x30 7]; if {$got ne {97 0 93 0 124 16 0}} { puts stderr "FAIL vector 255: got $got expected {97 0 93 0 124 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {137 30 12 140 199 235 190 218 169 226 249 111 89 144 20 234 27 213 137 255 163 254 3 13 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {24 0 175 255 91 0}
  set got [g3r 0x30 7]; if {$got ne {128 0 112 0 183 12 0}} { puts stderr "FAIL vector 256: got $got expected {128 0 112 0 183 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {60 242 152 193 143 252 206 220 212 4 60 53 89 204 88 13 165 220 68 1 123 1 89 7 0 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {206 1 73 1 219 0}
  set got [g3r 0x30 7]; if {$got ne {90 0 246 255 175 5 64}} { puts stderr "FAIL vector 257: got $got expected {90 0 246 255 175 5 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {3 245 107 61 193 241 5 11 28 16 244 60 20 62 3 8 168 242 21 255 35 0 197 11 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {201 255 82 0 162 255}
  set got [g3r 0x30 7]; if {$got ne {115 0 110 0 173 11 0}} { puts stderr "FAIL vector 258: got $got expected {115 0 110 0 173 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {178 30 171 34 210 211 120 55 108 229 175 17 59 247 58 209 53 213 82 254 178 0 189 1 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {171 1 135 0 215 254}
  set got [g3r 0x30 7]; if {$got ne {141 0 255 255 230 1 64}} { puts stderr "FAIL vector 259: got $got expected {141 0 255 255 230 1 64}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {190 83 162 191 191 195 229 177 102 240 30 164 232 40 251 101 233 203 13 254 5 255 14 14 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {151 254 102 255 144 254}
  set got [g3r 0x30 7]; if {$got ne {84 0 36 0 93 13 0}} { puts stderr "FAIL vector 260: got $got expected {84 0 36 0 93 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {84 120 191 2 83 17 136 12 130 158 105 184 70 12 160 72 63 159 50 1 191 1 106 7 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {175 255 0 0 24 0}
  set got [g3r 0x30 7]; if {$got ne {139 0 78 0 54 7 0}} { puts stderr "FAIL vector 261: got $got expected {139 0 78 0 54 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {174 163 242 16 78 77 180 181 134 196 79 180 67 27 77 151 130 55 235 0 205 255 112 19 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {237 5 74 7 34 7}
  set got [g3r 0x30 7]; if {$got ne {162 0 113 1 57 16 128}} { puts stderr "FAIL vector 262: got $got expected {162 0 113 1 57 16 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {40 2 232 214 4 49 128 254 240 206 238 214 242 63 60 0 98 253 60 255 138 0 143 12 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {233 254 199 255 63 0}
  set got [g3r 0x30 7]; if {$got ne {115 0 90 0 117 11 0}} { puts stderr "FAIL vector 263: got $got expected {115 0 90 0 117 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {82 21 225 255 35 232 154 234 191 241 243 236 113 245 166 28 108 246 182 0 11 0 129 18 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {15 0 27 0 88 0}
  set got [g3r 0x30 7]; if {$got ne {136 0 107 0 125 18 0}} { puts stderr "FAIL vector 264: got $got expected {136 0 107 0 125 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {102 205 32 60 52 163 35 213 103 83 106 77 237 101 237 64 125 242 92 0 104 0 246 22 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {241 255 244 255 177 255}
  set got [g3r 0x30 7]; if {$got ne {139 0 106 0 226 22 0}} { puts stderr "FAIL vector 265: got $got expected {139 0 106 0 226 22 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {5 159 36 20 138 70 114 47 11 184 199 85 243 55 239 95 135 49 30 0 106 0 97 1 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {229 254 102 255 61 1}
  set got [g3r 0x30 7]; if {$got ne {211 6 77 252 120 0 96}} { puts stderr "FAIL vector 266: got $got expected {211 6 77 252 120 0 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {183 41 90 209 152 242 154 214 9 231 15 214 87 25 2 36 142 209 130 1 119 0 74 9 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {3 3 84 7 221 6}
  set got [g3r 0x30 7]; if {$got ne {18 0 144 1 159 9 128}} { puts stderr "FAIL vector 267: got $got expected {18 0 144 1 159 9 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {223 11 192 241 236 229 2 227 73 244 52 249 123 249 38 26 190 238 242 254 219 1 61 16 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {198 255 199 255 65 0}
  set got [g3r 0x30 7]; if {$got ne {110 0 75 0 26 16 0}} { puts stderr "FAIL vector 268: got $got expected {110 0 75 0 26 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {141 231 52 239 1 12 231 11 189 3 120 29 33 239 251 26 100 3 110 1 110 0 184 18 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {158 255 207 255 25 0}
  set got [g3r 0x30 7]; if {$got ne {150 0 101 0 190 18 0}} { puts stderr "FAIL vector 269: got $got expected {150 0 101 0 190 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {19 232 116 172 14 85 194 117 224 225 136 3 166 18 15 83 213 86 25 254 208 0 194 19 189 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {103 0 221 248 225 253}
  set got [g3r 0x30 7]; if {$got ne {127 1 87 255 188 7 96}} { puts stderr "FAIL vector 270: got $got expected {127 1 87 255 188 7 96}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {231 34 21 207 182 105 53 140 106 253 9 37 89 243 180 144 172 208 121 1 138 254 111 7 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {154 1 13 255 121 0}
  set got [g3r 0x30 7]; if {$got ne {215 0 198 0 107 8 0}} { puts stderr "FAIL vector 271: got $got expected {215 0 198 0 107 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {123 9 112 225 239 255 240 14 178 4 24 228 170 26 60 8 168 15 57 255 205 1 48 18 192 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {182 254 83 255 151 255}
  set got [g3r 0x30 7]; if {$got ne {121 0 89 0 118 17 0}} { puts stderr "FAIL vector 272: got $got expected {121 0 89 0 118 17 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {170 252 109 30 172 246 16 3 248 246 116 225 82 224 236 251 8 254 237 254 4 255 173 8 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {245 255 62 0 226 255}
  set got [g3r 0x30 7]; if {$got ne {115 0 120 0 175 8 0}} { puts stderr "FAIL vector 273: got $got expected {115 0 120 0 175 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {243 30 7 51 226 232 107 202 172 34 204 4 89 16 8 17 124 59 51 255 107 1 90 16 0 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {5 0 52 0 179 255}
  set got [g3r 0x30 7]; if {$got ne {112 0 59 0 33 16 0}} { puts stderr "FAIL vector 274: got $got expected {112 0 59 0 33 16 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {61 35 235 48 123 21 102 20 230 219 192 48 96 49 1 236 136 220 116 255 14 255 94 13 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {20 0 193 255 186 255}
  set got [g3r 0x30 7]; if {$got ne {121 0 115 0 167 13 0}} { puts stderr "FAIL vector 275: got $got expected {121 0 115 0 167 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {70 6 55 59 118 23 80 192 31 6 148 1 55 255 128 232 134 59 126 1 240 0 85 12 192 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {188 255 212 255 229 255}
  set got [g3r 0x30 7]; if {$got ne {147 0 88 0 76 12 0}} { puts stderr "FAIL vector 276: got $got expected {147 0 88 0 76 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {109 38 247 49 234 244 180 47 15 226 102 30 140 18 124 229 200 200 84 254 44 1 36 20 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {180 255 252 255 165 255}
  set got [g3r 0x30 7]; if {$got ne {106 0 97 0 94 20 0}} { puts stderr "FAIL vector 277: got $got expected {106 0 97 0 94 20 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {18 57 138 69 209 81 22 235 20 98 58 187 174 150 52 18 254 57 119 254 99 255 195 20 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {75 0 235 255 160 255}
  set got [g3r 0x30 7]; if {$got ne {81 0 117 0 234 19 0}} { puts stderr "FAIL vector 278: got $got expected {81 0 117 0 234 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {187 20 39 44 111 41 241 6 195 210 188 44 38 60 1 246 143 236 180 1 74 0 48 3 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {35 0 17 0 63 0}
  set got [g3r 0x30 7]; if {$got ne {205 0 90 0 59 3 0}} { puts stderr "FAIL vector 279: got $got expected {205 0 90 0 59 3 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {61 212 50 14 125 44 182 237 228 50 198 221 8 213 226 219 66 225 12 254 35 0 199 8 64 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {67 5 232 249 34 4}
  set got [g3r 0x30 7]; if {$got ne {192 255 252 1 178 6 144}} { puts stderr "FAIL vector 280: got $got expected {192 255 252 1 178 6 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {236 252 60 60 105 21 83 13 146 21 60 197 122 193 162 1 108 242 129 0 168 0 69 7 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {142 254 120 255 67 255}
  set got [g3r 0x30 7]; if {$got ne {122 0 76 0 211 8 0}} { puts stderr "FAIL vector 281: got $got expected {122 0 76 0 211 8 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {31 219 104 35 128 38 192 205 26 245 229 217 122 241 208 203 21 34 33 255 100 0 158 12 0 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {248 254 160 0 103 0}
  set got [g3r 0x30 7]; if {$got ne {134 0 89 0 142 12 0}} { puts stderr "FAIL vector 282: got $got expected {134 0 89 0 142 12 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {159 192 246 196 167 170 221 156 224 4 63 70 81 225 50 106 83 205 148 254 183 255 85 8 128 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {20 7 53 5 30 255}
  set got [g3r 0x30 7]; if {$got ne {20 0 212 0 71 14 128}} { puts stderr "FAIL vector 283: got $got expected {20 0 212 0 71 14 128}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {167 50 196 156 184 48 248 109 183 50 246 244 177 244 168 48 222 110 247 0 144 0 97 2 64 1 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {80 251 157 255 6 255}
  set got [g3r 0x30 7]; if {$got ne {138 253 62 8 56 1 144}} { puts stderr "FAIL vector 284: got $got expected {138 253 62 8 56 1 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {255 253 26 219 65 52 41 213 243 217 125 227 129 47 33 220 126 232 108 0 19 1 245 6 128 0 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {41 254 170 0 90 255}
  set got [g3r 0x30 7]; if {$got ne {118 0 55 0 117 5 0}} { puts stderr "FAIL vector 285: got $got expected {118 0 55 0 117 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {202 14 45 241 50 24 146 27 11 1 201 239 185 6 87 28 64 13 53 0 118 255 73 13 0 2 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {178 254 48 253 38 249}
  set got [g3r 0x30 7]; if {$got ne {29 0 78 0 123 10 0}} { puts stderr "FAIL vector 286: got $got expected {29 0 78 0 123 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {17 215 200 232 160 212 246 26 156 36 245 210 39 41 235 208 94 242 230 0 111 1 182 7 64 1 128 0 106 0 1 0 0 1 212 0}
  g3w 0x24 {87 251 47 254 255 251}
  set got [g3r 0x30 7]; if {$got ne {208 1 49 0 231 6 32}} { puts stderr "FAIL vector 287: got $got expected {208 1 49 0 231 6 32}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {6 27 113 14 58 9 95 2 200 235 177 24 249 16 213 235 219 237 54 255 232 255 23 4 0 2 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {5 252 139 1 152 255}
  set got [g3r 0x30 7]; if {$got ne {220 254 20 1 169 2 144}} { puts stderr "FAIL vector 288: got $got expected {220 254 20 1 169 2 144}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {92 226 198 199 131 248 233 253 135 9 191 192 175 56 243 226 192 249 191 255 160 254 35 11 64 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {116 6 9 251 100 3}
  set got [g3r 0x30 7]; if {$got ne {140 0 202 0 198 18 0}} { puts stderr "FAIL vector 289: got $got expected {140 0 202 0 198 18 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {249 30 40 37 24 214 14 212 207 45 35 8 184 34 214 24 175 47 169 1 253 255 126 15 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {36 250 77 251 128 254}
  set got [g3r 0x30 7]; if {$got ne {69 0 97 0 95 9 0}} { puts stderr "FAIL vector 290: got $got expected {69 0 97 0 95 9 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {67 255 186 203 235 36 99 39 136 226 15 215 112 50 63 22 131 32 119 0 51 255 29 14 192 0 128 0 106 0 8 0 0 1 212 0}
  g3w 0x24 {52 255 128 1 135 254}
  set got [g3r 0x30 7]; if {$got ne {105 0 121 0 66 13 0}} { puts stderr "FAIL vector 291: got $got expected {105 0 121 0 66 13 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {197 42 115 208 99 2 45 213 252 218 222 29 49 235 114 234 114 199 11 1 234 255 162 2 85 2 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {170 255 100 0 182 255}
  set got [g3r 0x30 7]; if {$got ne {235 0 152 0 221 2 0}} { puts stderr "FAIL vector 292: got $got expected {235 0 152 0 221 2 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {174 2 67 10 227 192 203 10 170 193 82 246 249 192 195 245 169 251 15 255 160 255 35 12 139 2 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {106 0 72 1 127 254}
  set got [g3r 0x30 7]; if {$got ne {170 0 180 0 160 11 0}} { puts stderr "FAIL vector 293: got $got expected {170 0 180 0 160 11 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {205 35 68 218 182 218 191 204 203 219 111 243 80 242 228 36 134 205 108 0 59 1 189 13 0 1 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {251 5 88 4 208 250}
  set got [g3r 0x30 7]; if {$got ne {184 0 173 0 13 19 0}} { puts stderr "FAIL vector 294: got $got expected {184 0 173 0 13 19 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {38 209 14 14 69 41 236 245 115 55 173 225 149 213 77 227 158 217 70 254 201 1 251 17 0 1 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {26 252 167 249 27 3}
  set got [g3r 0x30 7]; if {$got ne {148 0 160 0 140 21 0}} { puts stderr "FAIL vector 295: got $got expected {148 0 160 0 140 21 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {97 246 197 20 93 22 82 235 82 234 61 11 114 22 237 244 241 19 251 0 138 255 250 9 192 0 128 0 106 0 16 0 0 1 212 0}
  g3w 0x24 {138 0 205 254 236 255}
  set got [g3r 0x30 7]; if {$got ne {136 0 110 0 89 10 0}} { puts stderr "FAIL vector 296: got $got expected {136 0 110 0 89 10 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {153 1 121 121 74 5 247 253 189 250 120 121 147 121 81 254 247 1 6 0 22 254 159 4 128 0 128 0 106 0 32 0 0 1 212 0}
  g3w 0x24 {150 0 83 0 156 0}
  set got [g3r 0x30 7]; if {$got ne {143 0 123 0 190 5 0}} { puts stderr "FAIL vector 297: got $got expected {143 0 123 0 190 5 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {92 249 7 63 234 8 104 27 235 10 53 199 140 198 236 253 224 227 238 255 87 254 253 6 128 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {14 0 92 0 191 255}
  set got [g3r 0x30 7]; if {$got ne {132 0 130 0 10 7 0}} { puts stderr "FAIL vector 298: got $got expected {132 0 130 0 10 7 0}"; incr ::fails } else { incr ::ok }
  g3w 0x00 {181 233 210 247 115 21 44 233 183 4 19 234 113 2 109 225 226 246 174 0 162 1 84 4 192 0 128 0 106 0 64 0 0 1 212 0}
  g3w 0x24 {121 0 151 0 131 254}
  set got [g3r 0x30 7]; if {$got ne {126 0 16 0 70 4 0}} { puts stderr "FAIL vector 299: got $got expected {126 0 16 0 70 4 0}"; incr ::fails } else { incr ::ok }
  puts stderr "PASS immediate mode vectors: $::ok"
  puts stderr "FAILS $::fails"; exit
}
set ::ok 0
