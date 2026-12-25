// Прямой шлейф XP2 контроллера — XP1 держателя. MISO и /CD идут от карты.
reg [4:0] v;
assign {XP1[2],XP1[4],XP1[6],XS1[7],XS1[10]} = v;
integer i;
initial begin
    for (i=0; i<32; i=i+1) begin
        v = i; #10;
        `CHECK({XS1[1],XS1[2],XS1[5],XP1[8],XP1[10]} == v)
        `CHECK({XP1[1],XS1[4],R1[1],R2[1]} == 4'b1111)
        `CHECK({XP1[3],XP1[5],XP1[7],XP1[9],XS1[3],XS1[6],XS1[12]} == 0)
        `CHECK(XS1[11] === 1'bz)
    end
    done();
end
