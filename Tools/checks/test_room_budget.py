import unittest
from unittest.mock import patch
from room_budget import classification, gpu_parts, intervals
from test_pace import EXAMPLE


class RoomBudgetTest(unittest.TestCase):
    def test_change_of_room_overrides_timing(self):
        for cadence in (True, False):
            self.assertEqual(classification(False, cadence, 90), 'Revisar transición')

    def test_missed_display_overrides_reserve(self):
        self.assertEqual(classification(True, False, 45), 'Pierde refrescos')

    def test_full_reserve_required_without_rounding(self):
        self.assertEqual(classification(True, True, 39.9999), 'Sin margen suficiente')
        self.assertEqual(classification(True, True, 40), 'Cumple en la muestra')
        self.assertEqual(classification(True, True, 75, 1), 'Interrupción de audio')

    def test_peak_must_be_the_same_picture(self):
        record = [('sea_30','0.1234','12.1234','0.0023','0.4210')]
        self.assertEqual(gpu_parts('sea_30',12.6702,record)['list'],12.1234)
        for name,peak,parts in [('sea_1',12.6701,record),('sea_30',13.5,record),
                                ('sea_30',12.6701,record*2),('sea_30',12.6701,[])]:
            with self.assertRaises(ValueError):
                gpu_parts(name,peak,parts)

    def test_early_capture_and_instrumented_control(self):
        log = EXAMPLE.replace('New 3DS. New 3DS: yes.', 'Old 3DS. New 3DS: no.')
        log = log.replace('title', 'sea_15').replace('sea_T','sea').replace('300 steps','30 steps')
        log = log.replace('598 new pictures in 9.9948','60 new pictures in 1.0028')
        peak = ('logic sea_15: 0 single peak 0 ms, 30 double peak 23.3902 ms\n'
                'presented sea_15: 60 timed, build peak 6.5030 ms, gpu peak 11.6980 ms\n'
                'slowest sea_15: clear 0.4 list 10.0 copies 0.5 transfer 0.7980 ms\n')
        log = log.replace('  game   mean',peak+'  game   mean')
        extra = log[log.index('screen '):].replace('sea_15','cost15')
        dest = ('sea',15,1)
        visit = dict(start=dest,end=dest,actual='sea',room=15,player=15,elapsed=45)
        expected = [('sea_15',30,15,dest,45),('cost15',30,None,None,None)]
        with patch('room_budget.ingest',return_value={'sea_15':visit}):
            results = list(intervals('run',log+extra,expected,True))
            self.assertEqual(len(results),1)
            self.assertTrue(results[0]['arrival'])
            self.assertEqual(results[0]['status'],'Sin margen suficiente')
            visit['elapsed']=120
            self.assertFalse(next(intervals('run',log+extra,expected,True))['arrival'])
            with self.assertRaises(ValueError):
                list(intervals('run',log,expected,True))
