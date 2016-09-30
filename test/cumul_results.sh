tabs 40 >>/dev/null
for (( i=1 ; i<=$1 ; i++ ))
do
  grep "TC$i " test/test_report.txt |grep -v commit |tail -1 |tr -d "\n"
  echo -ne '\t'
  grep -B 2 "TC$i " test/test_report.txt |grep UTC |tail -1
done
