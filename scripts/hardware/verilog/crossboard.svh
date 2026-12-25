// Активный запрос тянет вход к земле, пустой слот оставляет подтяжку.
reg [7:0] v;
reg strap = 0;
assign XS2[43] = v[0] ? 1'b0 : 1'bz;
assign XS3[43] = (v[1] | strap) ? 1'b0 : 1'bz;
pullup(R1[2]), (R2[2]);
assign {XP1[60],XP1[27],XP1[16],XP1[61],XP1[40]} = v[7:3];
assign {XP1[84],XP1[83],XP1[82],XP1[81],XP1[36],XP1[37],XP1[38],XP1[39]} = v;
assign {DD1[10],DD1[11],DD1[12],DD1[13],DD1[17],DD1[16],DD1[15],DD1[14]} = v;
wire [7:0] timer = {DD2[1],DD2[2],DD2[3],DD2[4],DD2[5],DD2[6],DD2[7],DD2[8]};
wire hold_nand = ~(XS2[43] & XS3[43]);  // Предложенная функция вместо DD3.3.
`define SLOT(s) {s[56],s[39],s[55],s[54],s[19],s[21]}
integer i, errors=0;
initial begin
    for (i=0; i<256; i=i+1) begin
        v = i; #15;
        `CHECK(XP1[22] == &v[1:0])
        `CHECK(hold_nand == |v[1:0])
        if (i<4 && $test$plusargs("issues"))
            $display("HW-010 /HOLD0=%b /HOLD1=%b HOLD=%b NAND=%b",XS2[43],XS3[43],XP1[22],hold_nand);
        `CHECK(`SLOT(XS1) == {~v[7],v[6:3],v[0]})
        `CHECK(`SLOT(XS2) == `SLOT(XS1))
        `CHECK(`SLOT(XS3) == `SLOT(XS1))
        `CHECK({DD2[9],DD2[15],DD2[22],DD2[23],DD2[19]} == {v[6],v[6:3]})
        if (timer !== v) begin
            if (errors == 0) $display("VI53 D7..D0: %h -> %h",v,timer);
            errors = errors+1;
        end
        `CHECK({XS4[19],XS4[20],XS4[21],XS4[22],XS4[27],XS4[25],XS4[24],XS4[23]} == v)
    end
    if (errors) $fatal(1,"VI53 data errors %0d/256",errors);
    // Вторая плата отсутствует. Заглушка на XS3.43 восстанавливает запрос XS2.
    strap=1; v=0; #15;
    `CHECK(XP1[22] == 0)
    v=1; #15;
    `CHECK(XP1[22] == 1)
    if ($test$plusargs("issues")) $display("HW-010 XS3.43=GND: HOLD follows XS2 request");
    done();
end
