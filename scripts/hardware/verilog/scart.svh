// Только непрерывность проводников до выводов аналоговых компонентов.
reg [5:0] v;
assign {XP1[3],XP1[4],XP1[5],XP1[9],Q1[1],J1[2]} = v;
integer i;
initial begin
    for (i=0; i<64; i=i+1) begin
        v = i; #10;
        `CHECK({XS1[15],XS1[11],XS1[7],Q1[2],R2[1],XS1[8]} == v)
        `CHECK({XS1[5],XS1[9],XS1[13],XS1[17],XP1[1],XP1[2]} == 0)
    end
    done();
end
